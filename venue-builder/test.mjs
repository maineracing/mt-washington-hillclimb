import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {stripPosition, measuredRoutes, addHill, checkObjects, exportManifest} from './model.mjs';

// Absolute station grid under zoom, negative offsets, fractional route end and schema bounds.
assert.deepEqual(stripPosition(.25,.32,101,30,12,200,1),{station_m:109,offset_m:-6});
assert.deepEqual(stripPosition(.25,.68,101,30,12,200,.5),{station_m:108.5,offset_m:6});
assert.deepEqual(stripPosition(2,2,0,45,80,45.3,5),{station_m:45.3,offset_m:100});
assert.deepEqual(stripPosition(-1,-1,0,45,80,45.3,5),{station_m:0,offset_m:-100});
assert.deepEqual(stripPosition(.125,.5,0,10,12,10,.1),{station_m:1.3,offset_m:0});

assert.deepEqual(stripPosition(.15,.5,0,1,12,1,.1),{station_m:.2,offset_m:0});

const read = async path => JSON.parse(await readFile(new URL(path,import.meta.url),'utf8'));
const base = await read('../unreal/CarSim/Content/Data/venues.json');
const {assets} = await read('../unreal/CarSim/Content/Data/shared-assets.json');
const models = await read('../unreal/CarSim/Content/Data/rally-props.json');
const rally = assets.filter(a=>a.type==='rally');
assert.deepEqual(rally.map(a=>a.id).sort(),Object.keys(models).sort());
for (const key of ['chevron-left','chevron-right','warning','jump','tape','fence','hay-bale',
  'tire-wall','start','finish','timing-gate','checkpoint','marshal','photographer','spectator'])
  assert.ok(Object.hasOwn(models,'rally.'+key),key);
for(const {id,offset,hint,group} of rally) {
  assert.ok(group && hint && Number.isFinite(offset),id);
  const {faces,collision}=models[id];
  assert.ok(faces.length>0 && faces.length<=4096,id);
  assert.equal(Boolean(collision),['rally.hay-bale','rally.tire-wall'].includes(id),id);
  if(collision) assert.ok(collision.length===3 && collision.every(d=>d>0 && d<10),id);
  for(const [color,...p] of faces) {
    assert.match(color,/^[A-F0-9]{6}$/);
    assert.ok([9,12].includes(p.length) && p.every(x=>Number.isInteger(x) && Math.abs(x)<=20000),id);
    const [a,b,c,d,e,f]=p.slice(3,9).map((v,i)=>v-p[i%3]);
    assert.ok(Math.hypot(b*f-c*e,c*d-a*f,a*e-b*d)>0,id+' degenerate triangle');
  }
}
const inventory = await read('../content-manifest.json');
assert.equal(new Set(assets.map(a=>a.id)).size,assets.length);
for (const {mesh} of assets.filter(asset=>asset.type==='mesh')) {
  if (mesh.startsWith('/Game/VehicleLab/'))
    assert.ok(Object.hasOwn(inventory,mesh.slice('/Game/VehicleLab/'.length)+'.uasset'),mesh);
}
assert.deepEqual(JSON.parse(exportManifest(base,assets)),base);
const copy=structuredClone(base);
const hill={id:'test.pine', name:'Pine Ridge', map:'/Game/PineRidge/Maps/Ascent', length:3250};
const key=addHill(copy,hill);
assert.throws(()=>addHill(copy,hill),/already exists/);
assert.throws(()=>addHill(copy,{...hill,id:'test.bad',map:'/Game/../Test'}),/path/);
const {route}=measuredRoutes(copy).find(r=>r.key===key);
const pair=[-3,3].map(offset_m=>({asset:'cone.orange',station_m:90,offset_m}));
route.objects=[...pair,{asset:'road.edge-post',station_m:95,offset_m:4,height_m:-0.1,yaw_deg:90}];
route.objects.push(...rally.map((a,i)=>({asset:a.id,station_m:200+20*i,offset_m:a.offset,yaw_deg:25})));
const ready=JSON.parse(exportManifest(copy,assets));
assert.deepEqual(ready.venues.slice(0,-1),base.venues);
assert.deepEqual(ready.venues.at(-1).routes[0].objects,route.objects);
for (const patch of [{asset:'cone.missing'},{offset_m:101},{station_m:3251},{yaw_deg:NaN},{height_m:null},{typo:1}])
  assert.throws(()=>checkObjects(route,[{...pair[0],...patch}],assets));
assert.throws(()=>checkObjects(route,[...pair,...pair],assets),/already/);
assert.throws(()=>checkObjects(route,Array(513).fill(pair[0]),assets),/512/);
console.log('Builder round trip, shared mesh inventory and invalid placement checks passed.');
