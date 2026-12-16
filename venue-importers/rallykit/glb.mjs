// RallyKit's Blender GLB profile, not a general glTF scene loader.
// Flatten static nodes and bind-pose geometry. Ignore animated joint transforms.
function check(ok, message) {
  if (!ok) throw Error(message);
}
function ref(list,index,kind) {
  const entry=Array.isArray(list) && Number.isSafeInteger(index) && index>=0 && list[index];
  check(entry && typeof entry==='object' && !Array.isArray(entry),'Invalid '+kind+' reference');
  return entry;
}
function transform(node, parent) {
  check(node.matrix===undefined, 'Expected Blender TRS nodes');
  function vector(key,fallback) {
    const value=node[key]===undefined ? fallback : node[key];
    check(Array.isArray(value) && value.length===fallback.length && value.every(Number.isFinite),'Invalid node '+key);
    return value;
  }
  const [x,y,z,w]=vector('rotation',[0,0,0,1]);
  check(Math.abs(Math.hypot(x,y,z,w)-1)<.001,'Invalid rotation quaternion');
  const scale=vector('scale',[1,1,1]), offset=vector('translation',[0,0,0]);
  check(scale.every(v=>v>0), 'Invalid node scale');
  return ([a,b,c],normal=false)=>{
    const p=a*(normal?1/scale[0]:scale[0]), q=b*(normal?1/scale[1]:scale[1]), r=c*(normal?1/scale[2]:scale[2]);
    const i=2*(y*r-z*q), j=2*(z*p-x*r), k=2*(x*q-y*p);
    return parent([p+w*i+y*k-z*j+(normal?0:offset[0]),
      q+w*j+z*i-x*k+(normal?0:offset[1]),
      r+w*k+x*j-y*i+(normal?0:offset[2])],normal);
  };
}
function srgb(x) {
  check(Number.isFinite(x) && x>=0 && x<=1,'Invalid base color');
  return Math.round(255*(x<=.0031308 ? 12.92*x : 1.055*x**(1/2.4)-.055));
}
export function convertGLB(bytes) {
  check(bytes.length>=28 && bytes.toString('ascii',0,4)==='glTF' && bytes.readUInt32LE(4)===2 &&
    bytes.readUInt32LE(8)===bytes.length && bytes.toString('ascii',16,20)==='JSON','Invalid GLB header');
  const end=20+bytes.readUInt32LE(12);
  check(end+8<=bytes.length && bytes.toString('ascii',end+4,end+8)==='BIN\0' &&
    end+8+bytes.readUInt32LE(end)===bytes.length,'Invalid GLB binary chunk');
  const doc=JSON.parse(bytes.toString('utf8',20,end)), data=bytes.subarray(end+8);
  check(doc?.asset?.version==='2.0' && Array.isArray(doc.buffers) && doc.buffers.length===1 &&
    Number.isSafeInteger(doc.buffers[0]?.byteLength) && doc.buffers[0].byteLength>0 && doc.buffers[0].uri===undefined &&
    doc.buffers[0].byteLength<=data.length && !doc.extensionsRequired?.length,'Unsupported GLB profile');
  function accessor(index, vector) {
    const a=ref(doc.accessors,index,'accessor'), v=ref(doc.bufferViews,a.bufferView,'buffer view');
    const width=vector?12:({5121:1,5123:2,5125:4})[a.componentType];
    for(const offset of [v.byteOffset,a.byteOffset])
      check(offset===undefined || (Number.isSafeInteger(offset) && offset>=0),'Invalid accessor offset');
    const start=(v.byteOffset??0)+(a.byteOffset??0), stride=v.byteStride??width;
    check(!a.sparse && !a.normalized && v.buffer===0 && Number.isInteger(a.componentType) && width &&
      v.byteStride!==null && Number.isSafeInteger(stride) && stride>=width && Number.isSafeInteger(v.byteLength) &&
      (vector ? a.type==='VEC3' && a.componentType===5126 : a.type==='SCALAR') &&
      Number.isSafeInteger(a.count) && a.count>0 && a.count<=300000 &&
      Number.isSafeInteger(start) && start>=0 && (a.byteOffset??0)>=0 &&
      (a.byteOffset??0)+(a.count-1)*stride+width<=v.byteLength &&
      (v.byteOffset??0)+v.byteLength<=doc.buffers[0].byteLength,'Invalid GLB accessor');
    return {count:a.count, at(i) {
      const p=start+i*stride;
      return vector ? [data.readFloatLE(p),data.readFloatLE(p+4),data.readFloatLE(p+8)] : data.readUIntLE(p,width);
    }};
  }

  const parts=[], seen=new Set(), measurements={};
  let vertices=0, indices=0;
  function visit(index, parent, depth) {
    check(depth<64 && !seen.has(index),'Invalid scene hierarchy');
    seen.add(index);
    const node=ref(doc.nodes,index,'node'), convert=transform(node,parent);
    for (const key of ['tyre_radius_m','wheelbase_m']) {
      const n=node.extras?.[key];
      if(Number.isFinite(n) && n>0) measurements[key]??=n;
    }
    const primitives=node.mesh===undefined ? [] : ref(doc.meshes,node.mesh,'mesh').primitives;
    check(Array.isArray(primitives) && (node.mesh===undefined || primitives.length),'Invalid mesh primitives');
    for(const part of primitives) {
      check(part && (part.mode??4)===4,'Expected indexed triangles');
      const pos=accessor(part.attributes?.POSITION,true), norm=accessor(part.attributes?.NORMAL,true);
      const idx=accessor(part.indices,false);
      const material=part.material===undefined ? {} : ref(doc.materials,part.material,'material');
      const factor=material.pbrMetallicRoughness?.baseColorFactor ?? [1,1,1,1];
      check(pos.count===norm.count && idx.count%3===0 && Array.isArray(factor) && factor.length===4 &&
        factor.every(v=>Number.isFinite(v) && v>=0 && v<=1),'Invalid primitive');
      parts.push({convert,pos,norm,idx,color:factor.slice(0,3).map(srgb)});
      vertices+=pos.count;
      indices+=idx.count;
      check(vertices<=200000 && indices<=300000,'Model exceeds RallyKit limits');
    }
    check(node.children===undefined || Array.isArray(node.children),'Invalid node children');
    for(const child of node.children??[]) visit(child,convert,depth+1);
  }
  // Blender +Y faces approaching traffic at yaw zero. GLB is Y-up, -Z forward.
  const scene=ref(doc.scenes,doc.scene===undefined ? 0 : doc.scene,'scene');
  check(Array.isArray(scene.nodes),'Invalid scene nodes');
  for (const root of scene.nodes) visit(root,([x,y,z])=>[z,-x,y],0);
  check(parts.length,'No geometry in GLB');
  // RKM1 little endian: counts, xyz metres, RGBX, signed normal XYZ + pad, uint32 indices.
  const output=Buffer.alloc(12+20*vertices+4*indices);
  output.write('RKM1');
  output.writeUInt32LE(vertices,4);
  output.writeUInt32LE(indices,8);
  let base=0, cursor=12+vertices*20;
  const lo=[Infinity,Infinity,Infinity], hi=lo.map(x=>-x);
  for(const {convert,pos,norm,idx,color} of parts) {
    for(let i=0;i<pos.count;i++) {
      const p=convert(pos.at(i)), n=convert(norm.at(i),true), length=Math.hypot(...n);
      const start=12+20*(base+i);
      check(length>0 && Number.isFinite(length),'Bad normal');
      for(let k=0;k<3;k++) {
        check(Math.abs(p[k])<100,'Invalid vertex');
        lo[k]=Math.min(lo[k],p[k]);
        hi[k]=Math.max(hi[k],p[k]);
        output.writeFloatLE(p[k],start+k*4);
        output[start+12+k]=color[k];
        output.writeInt8(Math.round(n[k]*127/length),start+16+k);
      }
    }
    for(let i=0;i<idx.count;i++,cursor+=4) {
      const index=idx.at(i);
      check(index<pos.count,'Bad triangle index');
      output.writeUInt32LE(base+index,cursor);
    }
    base+=pos.count;
  }
  const size=[1,0,2].map(k=>Number((hi[k]-lo[k]).toFixed(3)));
  return {output,triangles:indices/3,size,measurements,clips:(doc.animations??[]).map(a=>a.name)};
}
