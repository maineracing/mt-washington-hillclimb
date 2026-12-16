import {readFile,stat} from 'node:fs/promises';
import {join} from 'node:path';
import {libraryDir,digest} from '../venue-importers/rallykit/import.mjs';

async function readOptional(file) {
  try {
    if((await stat(file)).size>4194304) throw Error('Oversized RallyKit document');
    return JSON.parse(await readFile(file,'utf8'));
  } catch(error) {
    if(error.code==='ENOENT') return null;
    throw error;
  }
}

// Only serve generated, content-addressed files from the current local import.
async function catalogFiles(root) {
  const catalog=await readOptional(join(root,'catalog.json'));
  if(!catalog) return {assets:[],files:new Map()};
  const {assets}=catalog, ids=new Set(), files=new Map();
  if(catalog.schema_version!==1 || catalog.library!=='rallykit' || !Array.isArray(assets) || !assets.length || assets.length>256)
    throw Error('Invalid RallyKit catalog');
  for(const item of assets) {
    if(!item || typeof item.id!=='string' || !/^rallykit\.[a-z][a-z0-9-]{0,62}$/.test(item.id) || ids.has(item.id) || item.type!=='rallykit' ||
      typeof item.name!=='string' || typeof item.group!=='string' || typeof item.collection!=='string' ||
      !Number.isFinite(item.view) || !Number.isFinite(item.offset)) throw Error('Invalid RallyKit entry');
    ids.add(item.id);
    for(const [hash,ext] of [[item.hash,'rkm'],[item.thumbnail,'png']]) {
      if(typeof hash!=='string' || !/^[a-f0-9]{64}$/.test(hash)) throw Error('Invalid RallyKit hash');
      const name=hash+'.'+ext, file=join(root,'models',name);
      files.set('/rallykit/'+name,file);
    }
  }
  return {assets,files};
}

async function verifiedBytes(file,hash) {
  if((await stat(file)).size>5200012) throw Error('Oversized model');
  const bytes=await readFile(file);
  if(digest(bytes)!==hash) throw Error('Damaged model');
  return bytes;
}

// A direct asset URL can arrive before the catalog, or after another import.
export async function readAsset(path,root=libraryDir) {
  const {files}=await catalogFiles(root);
  const file=files.get(path);
  if(!file) return null;
  return verifiedBytes(file,path.slice('/rallykit/'.length,-4));
}

export async function readLibrary(root=libraryDir) {
  const {assets,files}=await catalogFiles(root);
  if(!assets.length) return {assets,files};
  for(const item of assets) {
    try {
      item.bytes=(await verifiedBytes(files.get('/rallykit/'+item.hash+'.rkm'),item.hash)).length;
      await verifiedBytes(files.get('/rallykit/'+item.thumbnail+'.png'),item.thumbnail);
    } catch {
      throw Error('Damaged model for '+item.name);
    }
  }
  let placements=null,warning='';
  try { placements=await readOptional(join(root,'placements.json')); }
  catch {warning='Invalid RallyKit placements.json. Loading models only.';}
  return {assets,files,placements,warning};
}
