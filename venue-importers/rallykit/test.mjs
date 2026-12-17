import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import {syncBuiltinESMExports} from 'node:module';
import {mkdtemp,mkdir,readFile,writeFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {digest,importKit} from './import.mjs';
import {convertGLB} from './glb.mjs';
import {readAsset,readLibrary} from '../../venue-builder/library.mjs';
import {exportDocuments,withPlacements} from '../../venue-builder/model.mjs';
import {rasterize} from '../../venue-builder/preview.mjs';

// Synthetic Blender-style indexed triangle. No external asset checkout needed in CI.
function fixture() {
  const binary=Buffer.alloc(80);
  [0,0,0,1,0,0,0,1,0,0,0,1,0,0,1,0,0,1].forEach((v,i)=>binary.writeFloatLE(v,i*4));
  binary.writeUInt16LE(1,74);
  binary.writeUInt16LE(2,76);
  const json=JSON.stringify({
    asset:{version:'2.0'},scenes:[{nodes:[0]}],
    nodes:[{children:[1],translation:[1,0,0],extras:{wheelbase_m:2.65,tyre_radius_m:.337}},
      {mesh:0,translation:[0,0,-1],rotation:[0,Math.SQRT1_2,0,Math.SQRT1_2]}],
    meshes:[{primitives:[{attributes:{POSITION:0,NORMAL:1},indices:2,material:0}]}],
    materials:[{pbrMetallicRoughness:{baseColorFactor:[1,0,0,1]}}],
    buffers:[{byteLength:80}],
    bufferViews:[0,36,72].map(byteOffset=>({buffer:0,byteOffset,byteLength:byteOffset===72?8:36})),
    accessors:[0,1,2].map(bufferView=>({bufferView,count:3,type:bufferView===2?'SCALAR':'VEC3',
      componentType:bufferView===2?5123:5126}))
  });
  const text=Buffer.from(json.padEnd(Math.ceil(json.length/4)*4,' '));
  const word=n=>{const b=Buffer.alloc(4);b.writeUInt32LE(n);return b;};
  return Buffer.concat([Buffer.from('glTF'),word(2),word(28+text.length+80),word(text.length),
    Buffer.from('JSON'),text,word(80),Buffer.from('BIN\0'),binary]);
}

const bytes=fixture(), m=convertGLB(bytes);
assert.equal(m.output.toString('ascii',0,4),'RKM1');
assert.deepEqual(m.size,[0,1,1]);
assert.equal(m.output.readFloatLE(12),-1);
assert.equal(m.output.readFloatLE(16),-1);
assert.equal(m.output.readFloatLE(32),-2);
assert.equal(m.measurements.wheelbase_m,2.65);
for(const corrupt of [b=>b.writeUInt32LE(0),b=>b.writeUInt32LE(1,8),
    b=>b.writeUInt32LE(999999,b.length-4),b=>b.writeFloatLE(NaN,12)]){
  const bytes=Buffer.from(m.output);
  corrupt(bytes);
  assert.throws(()=>rasterize({},new DataView(bytes.buffer,bytes.byteOffset,bytes.length),0,32,32),/Invalid/);
}
assert.ok(rasterize({view:-55},new DataView(m.output.buffer,m.output.byteOffset,m.output.length),0,32,32).some(Boolean));
const bad=Buffer.from(bytes);
bad.writeUInt16LE(4,bad.length-4);
assert.throws(()=>convertGLB(bad),/triangle index/);
assert.throws(()=>convertGLB(bytes.subarray(0,50)),/header/);

const root=await mkdtemp(join(tmpdir(),'rallykit-test-'));
try {
  const src=join(root,'RallyKit','assets'), dest=join(root,'saved');
  await mkdir(join(src,'GLB'),{recursive:true});
  assert.deepEqual((await readLibrary(dest)).assets,[]);
  const catalog=file=>JSON.stringify({units:'m',forward:'+Y',assets:[
    {file,name:'Example',triangles:1,size_m:[.001,1,1]}]});
  for(const key of ['catalog','weekend','service','vsc']) {
    const file='GLB/'+key+'.glb';
    await writeFile(join(src,file),bytes);
    await writeFile(join(src,key+'.json'),catalog(file));
  }
  await importKit(root,dest);
  const {assets}=await readLibrary(dest);
  assert.equal(assets.length,4);
  const base={venues:[{id:'club',routes:[{id:'road',length_m:500,topology:'point-to-point'}]}]};
  const kit={schema_version:1,library:'rallykit',routes:[{key:'club/road',objects:[
    {asset:'rallykit.weekend',station_m:4,offset_m:-8,yaw_deg:90}]}]};
  assert.deepEqual(exportDocuments(withPlacements(base,assets,kit),assets),{base,kit});
  assert.throws(()=>withPlacements(base,[],kit),/Unknown asset/);
  assert.throws(()=>withPlacements(base,assets,{...kit,routes:[...kit.routes,...kit.routes]}),/duplicate/);
  await writeFile(join(dest,'placements.json'),JSON.stringify(kit));
  await importKit(root,dest);
  assert.deepEqual((await readLibrary(dest)).placements,kit);
  await writeFile(join(src,'catalog.json'),catalog('GLB/../example.glb'));
  await assert.rejects(importKit(root,dest),/Invalid or duplicate/);
  assert.deepEqual((await readLibrary(dest)).assets,assets);
  await writeFile(join(dest,'models',assets[0].hash+'.rkm'),bad);
  await assert.rejects(readLibrary(dest),/Damaged model/);

  // Concurrent misses for the same model should consume just one cache entry
  // even when the combined reads exceed the 32 MiB limit.
  const model=Buffer.alloc(4*1024*1024,7), hash=digest(model);
  await writeFile(join(dest,'models',hash+'.rkm'),model);
  await writeFile(join(dest,'catalog.json'),JSON.stringify({
    schema_version:1,library:'rallykit',assets:[{...assets[0],hash}]
  }));
  const url='/rallykit/'+hash+'.rkm';
  // Hold all model reads until every request has seen a miss.
  const originalRead=fs.readFile, gate=Promise.withResolvers();
  let waiting=0;
  fs.readFile=async(file,...options)=>{
    if(file!==join(dest,'models',hash+'.rkm')) return originalRead(file,...options);
    if(++waiting===12) gate.resolve();
    await gate.promise;
    return model;
  };
  syncBuiltinESMExports();
  try {
    await Promise.all(Array.from({length:12},async()=>{
      const response=await readAsset(url,dest);
      assert.ok(response.equals(model));
      response[0]=0;
    }));
    assert.equal(waiting,12);
    assert.ok((await readAsset(url,dest)).equals(model));
    assert.equal(waiting,12,'concurrent reads must not evict the only model');
  } finally {
    fs.readFile=originalRead;
    syncBuiltinESMExports();
  }
  assert.ok((await readAsset(url,dest)).equals(model));
} finally {
  await rm(root,{recursive:true,force:true});
}
console.log('RallyKit conversion, previews, separate exports and recovery checks passed.');
