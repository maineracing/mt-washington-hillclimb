import {readFile,writeFile,mkdir,rename,unlink,realpath,stat} from 'node:fs/promises';
import {join,resolve,dirname} from 'node:path';
import {fileURLToPath,pathToFileURL} from 'node:url';
import {createHash,randomUUID} from 'node:crypto';
import {crc32,deflateSync} from 'node:zlib';
import {convertGLB} from './glb.mjs';
import {rasterize} from '../../venue-builder/preview.mjs';

export const libraryDir=fileURLToPath(new URL('../../unreal/CarSim/Saved/RallyKit/',import.meta.url));
export const digest=data=>createHash('sha256').update(data).digest('hex');
const collections={catalog:'Course controls',weekend:'Rally Weekend',service:'Service park',vsc:'Vermont SportsCar'};

function thumbnail(asset,bytes) {
  const size=112;
  const rgba=rasterize(asset,new DataView(bytes.buffer,bytes.byteOffset,bytes.length),0,size,size);
  const raw=Buffer.alloc(size*(1+size*4));
  for(let y=0;y<size;y++) raw.set(rgba.subarray(y*size*4,(y+1)*size*4),1+y*(size*4+1));
  const header=Buffer.alloc(13);
  header.writeUInt32BE(size);
  header.writeUInt32BE(size,4);
  header[8]=8; header[9]=6;
  function chunk(tag,data) {
    const b=Buffer.alloc(data.length+12);
    b.writeUInt32BE(data.length);
    b.write(tag,4);
    b.set(data,8);
    b.writeUInt32BE(crc32(b.subarray(4,-4)),b.length-4);
    return b;
  }
  return Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),chunk('IHDR',header),
    chunk('IDAT',deflateSync(raw)),chunk('IEND',Buffer.alloc(0))]);
}

function describe(key,slug,model) {
  const parked=key==='vsc'||!!model.measurements.wheelbase_m;
  const person=/marshal|photographer|timekeeper|^spectator$|waving-fan/.test(slug);
  const group=parked?'Parked vehicles':person?'People':collections[key];
  const hint=parked?'Parked display model.':model.clips.length?'Static pose. Animation disabled.':
    slug==='traffic-cone'?'Decorative cone. Use a base cone for physics.':'Static scenery.';
  return {group,collection:collections[key],offset:Math.max(person?8:parked?10:5.5,Math.ceil(model.size[0]/2+5)),
    view:parked?135:person?22:12,hint:hint+' '+model.size.join(' × ')+' m (W × L × H).'};
}

async function sourceFile(directory,name,limit) {
  const file=await realpath(join(directory,name));
  if(dirname(file)!==directory || (await stat(file)).size>limit) throw Error('Invalid source file '+name);
  return readFile(file);
}

export async function importKit(project,destination=libraryDir) {
  const source=await realpath(join(project,'RallyKit','assets'));
  const folder=await realpath(join(source,'GLB'));
  if(dirname(folder)!==source) throw Error('GLB folder must be inside RallyKit/assets');
  const assets=[], seen=new Set();
  const models=join(destination,'models');
  await mkdir(models,{recursive:true});
  for(const key of Object.keys(collections)) {
    const input=JSON.parse(await sourceFile(source,key+'.json',1024*1024));
    if(input.units!=='m'||input.forward!=='+Y'||!Array.isArray(input.assets)||!input.assets.length)
      throw Error('Expected a nonempty metre, +Y catalog in '+key+'.json');
    for(const row of input.assets) {
      const slug=/^GLB\/([a-z][a-z0-9-]{0,62})\.glb$/.exec(row.file)?.[1];
      if(!slug||seen.has(slug)||typeof row.name!=='string'||!row.name.trim()||assets.length>=256)
        throw Error('Invalid or duplicate asset '+row.file);
      seen.add(slug);
      const glb=await sourceFile(folder,slug+'.glb',16*1024*1024);
      let model;
      try { model=convertGLB(glb); } catch(e) { throw Error(row.file+' — '+e.message); }
      if(row.triangles!==model.triangles || !Array.isArray(row.size_m)||row.size_m.length!==3 ||
        row.size_m.some((n,i)=>!Number.isFinite(n)||n<=0||Math.abs(n-model.size[i])>(model.clips.length ? .25 : .02)))
        throw Error('Geometry differs from catalog for '+row.file);
      const hash=digest(model.output);
      const item={id:'rallykit.'+slug,type:'rallykit',name:row.name,...describe(key,slug,model),
        source:row.file,source_sha256:digest(glb),hash,triangles:model.triangles,size_m:model.size,
        ...model.measurements,clips:model.clips};
      const png=thumbnail(item,model.output);
      item.thumbnail=digest(png);
      await writeFile(join(models,hash+'.rkm'),model.output);
      await writeFile(join(models,item.thumbnail+'.png'),png);
      assets.push(item);
    }
  }
  // Only switch catalogs after the entire import succeeds. Never touch user placements.
  const temp=join(destination,randomUUID()+'.tmp');
  try {
    await writeFile(temp,JSON.stringify({schema_version:1,library:'rallykit',assets},null,2)+'\n');
    await rename(temp,join(destination,'catalog.json'));
  } catch(error) {
    await unlink(temp).catch(()=>{});
    throw error;
  }
  return assets;
}

if(process.argv[1] && pathToFileURL(resolve(process.argv[1])).href===import.meta.url) {
  if(process.argv.length!==3) throw Error('Usage: node venue-importers/rallykit/import.mjs <rally-maps directory>');
  const assets=await importKit(process.argv[2]);
  console.log('Imported '+assets.length+' static RallyKit models into '+libraryDir);
}
