// Small orthographic previews of the same flat-shaded faces used by Unreal.
// Keep a depth buffer so lettering, cutouts and railings remain visible.
const cache=new Map();
export function renderProp(item,model) {
  if(!cache.has(item.id)) {
    const canvas=document.createElement('canvas');
    canvas.width=canvas.height=112;
    drawPreview(canvas,item,model,0);
    cache.set(item.id,canvas.toDataURL());
  }
  return cache.get(item.id);
}

export function drawPreview(canvas,item,model,yaw) {
  const {width,height}=canvas;
  const pixels=rasterize(item,model,yaw,width,height);
  canvas.getContext('2d').putImageData(new ImageData(pixels,width,height),0,0);
}

// Both the importer and the live inspector render the same geometry.
export function rasterize(item,model,yaw,w,h) {
  const side=item.group==='Boundaries' && item.id!=='rally.hay-bale';
  const angle=((item.view ?? (side ? 73 : 12))+yaw)*Math.PI/180;
  const tilt=(side ? .34 : .13), c=Math.cos(angle), s=Math.sin(angle);
  const ct=Math.cos(tilt), st=Math.sin(tilt);
  const pixels=new Uint8ClampedArray(w*h*4);
  const depth=new Float32Array(w*h).fill(-Infinity);
  let left=Infinity,right=-Infinity,top=Infinity,bottom=-Infinity;
  const points=[], polygons=[];
  function project(x,y,z) {
    if(!Number.isFinite(x)||!Number.isFinite(y)||!Number.isFinite(z)) throw Error("Invalid preview vertex");
    const u=s*x+c*y, away=c*x-s*y, v=-ct*z-st*away;
    left=Math.min(left,u); right=Math.max(right,u);
    top=Math.min(top,v); bottom=Math.max(bottom,v);
    points.push([u,v,-ct*away+st*z]);
  }
  if(model instanceof DataView) {
    if(model.byteLength<12 || model.getUint32(0)!==0x524b4d31) throw Error('Invalid RKM1 header');
    const vertices=model.getUint32(4,true), indices=model.getUint32(8,true);
    if(vertices<3 || vertices>200000 || !indices || indices>300000 || indices%3 ||
       12+20*vertices+4*indices!==model.byteLength) throw Error('Invalid RKM1 size');
    for(let i=12;i<12+20*vertices;i+=20)
      project(model.getFloat32(i,true),model.getFloat32(i+4,true),model.getFloat32(i+8,true));
    // Reverse Unreal winding for the preview.
    for(let i=12+20*vertices;i<12+20*vertices+4*indices;i+=12) {
      const a=model.getUint32(i,true),b=model.getUint32(i+8,true),c=model.getUint32(i+4,true);
      if(Math.max(a,b,c)>=vertices) throw Error('Invalid RKM1 index');
      polygons.push([a,b,c,model.getUint32(24+20*a)>>>8]);
    }
  } else for(const row of model.faces) {
    const a=points.length, rgb=parseInt(row[0],16);
    for(let i=1;i<row.length;i+=3) project(row[i],row[i+1],row[i+2]);
    polygons.push([a,a+1,a+2,rgb]);
    if(row.length===13) polygons.push([a,a+2,a+3,rgb]);
  }
  const scale=.92*Math.min(w/(right-left),h/(bottom-top));
  function triangle([x,y,z],[bx,by,bz],[cx,cy,cz],rgb) {
    const dx=bx-x, dy=by-y, dz=bz-z, ex=cx-x, ey=cy-y, ez=cz-z;
    const nx=dy*ez-dz*ey,ny=dz*ex-dx*ez,nz=dx*ey-dy*ex;
    if(nz<=0) return;
    const light=.62+.42*Math.max(0,(-.38*nx-.54*ny+.76*nz)/Math.hypot(nx,ny,nz));
    const xmax=Math.max(x,bx,cx),ymax=Math.max(y,by,cy);
    for(let j=Math.floor(Math.min(y,by,cy));j<=ymax;j++) {
      for(let i=Math.floor(Math.min(x,bx,cx));i<=xmax;i++) {
        const u=((i+.5-x)*ey-(j+.5-y)*ex)/nz;
        const v=(dx*(j+.5-y)-dy*(i+.5-x))/nz;
        if(u<0 || v<0 || u+v>1) continue;
        const d=z+u*dz+v*ez, k=j*w+i;
        if(d<=depth[k]) continue;
        depth[k]=d;
        pixels[4*k]=(rgb>>>16)*light;
        pixels[4*k+1]=((rgb>>8)&255)*light;
        pixels[4*k+2]=(rgb&255)*light;
        pixels[4*k+3]=255;
      }
    }
  }
  for(const p of points) {
    p[0]=w/2+(p[0]-(left+right)/2)*scale;
    p[1]=h/2+(p[1]-(top+bottom)/2)*scale;
    p[2]*=scale;
  }
  for(const [a,b,c,rgb] of polygons) triangle(points[a],points[b],points[c],rgb);
  return pixels;
}
