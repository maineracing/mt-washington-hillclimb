// The editor only changes route objects and appends compatible baked hills.
export function measuredRoutes(manifest) {
  return manifest.venues.flatMap(v => v.routes.filter(r => r.topology !== 'open')
    .map(route => ({key:v.id+'/'+route.id, name:[v.name, route.label].filter(Boolean).join(' / '), route})));
}

// The strip displays offsets at 36% of its height per range unit. Keep the
// projection fixed during a drag, including at outlying roadside objects.
export function stripPosition(x,y,start,span,range,length,step) {
  const ticks=step*10;
  const snap=n=>Math.round(n*10/ticks)*ticks/10;
  const station=snap(start+span*x);
  const offset=snap((y-.5)*range/.36);
  return {
    station_m:Math.min(length,Math.max(0,station)),
    offset_m:Math.min(100,Math.max(-100,offset)) || 0
  };
}

export function addHill(manifest, {id, name, map, length}) {
  if (!/^[a-z][a-z0-9-]*(\.[a-z0-9-]+)*$/.test(id) || id.length > 64)
    throw Error('Use a lowercase venue ID such as club.pine-ridge.');
  if (manifest.venues.some(v => v.id === id)) throw Error('This venue ID already exists.');
  if (!name.trim() || !/^\/Game\/(\w+\/)*\w+$/.test(map))
    throw Error('Enter a name and a /Game/ map path without an extension.');
  if (!(Number(length) > 0 && Number(length) <= 1000000)) throw Error('Check route length.');
  const route = {id:'ascent', description:'Start to summit', topology:'point-to-point',
    source:'hill-map', map, length_m:Number(length), surfaces:['mixed']};
  manifest.venues.push({id, name:name.trim(), routes:[route]});
  return id+'/ascent';
}

export function checkObjects(route, objects, assets) {
  if (!route.length_m || !Array.isArray(objects) || objects.length > 512)
    throw Error('Use up to 512 objects on a measured route.');
  const occupied = new Set();
  let kitBytes=0;
  for (const [index, obj] of objects.entries()) {
    const fail = reason => { throw Error('Object '+(index+1)+' · '+reason); };
    const asset=obj && assets.find(a=>a.id===obj.asset);
    if (!asset) fail('Unknown asset.');
    if (asset.type==='rallykit') {
      if (!Number.isSafeInteger(asset.bytes) || asset.bytes<=0) fail('Invalid model size in bytes.');
      if (asset.bytes>64*1024*1024-kitBytes) fail('RallyKit placements exceed 64 MiB on this route.');
      kitBytes+=asset.bytes;
    }
    const bounds = {station_m:[0,route.length_m], offset_m:[-100,100], height_m:[-20,20], yaw_deg:[-180,180]};
    for (const key of Object.keys(obj))
      if (key !== 'asset' && !Object.hasOwn(bounds,key)) fail('Unknown field '+key);
    for (const [key,[lo,hi]] of Object.entries(bounds)) {
      if ((key === 'height_m' || key === 'yaw_deg') && !(key in obj)) continue;
      if (!Number.isFinite(obj[key]) || obj[key] < lo || obj[key] > hi)
        fail(key+' must be between '+lo+' and '+hi+'.');
    }
    const location = [obj.asset,obj.station_m,obj.offset_m,obj.height_m || 0].join('/');
    if (occupied.has(location)) fail('This asset is already at that position.');
    occupied.add(location);
  }
}

// Keep the base manifest independently usable with all optional models removed.
const imported=obj=>typeof obj?.asset==='string' && obj.asset.startsWith('rallykit.');
export function exportDocuments(manifest,assets) {
  const base=structuredClone(manifest);
  const kit={schema_version:1,library:'rallykit',routes:[]};
  for (const {route,key} of measuredRoutes(base)) {
    if (route.objects===undefined) continue;
    checkObjects(route,route.objects,assets);
    const objects=route.objects.filter(imported);
    if(objects.length) {
      kit.routes.push({key,objects});
      route.objects=route.objects.filter(obj=>!imported(obj));
      if(!route.objects.length) delete route.objects;
    }
  }
  return {base,kit};
}
export function exportManifest(manifest,assets) {
  return JSON.stringify(exportDocuments(manifest,assets).base,null,2)+'\n';
}

export function withPlacements(base,assets,kit) {
  if (kit?.schema_version!==1 || kit.library!=='rallykit' || !Array.isArray(kit.routes))
    throw Error('Unsupported RallyKit placements file.');
  const result=structuredClone(base);
  const routes=new Map(measuredRoutes(result).map(({key,route})=>[key,route]));
  for (const entry of kit.routes) {
    const {key,objects}=entry??{};
    const route=routes.get(key);
    if (!route || !Array.isArray(objects) || !objects.every(imported))
      throw Error('Unknown or duplicate route, or invalid RallyKit placement.');
    routes.delete(key);
    route.objects=[...(route.objects??[]),...objects];
    checkObjects(route,route.objects,assets);
  }
  return result;
}
