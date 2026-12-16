import {createServer} from 'node:http';
import {readAsset,readLibrary} from './library.mjs';
import {readFile} from 'node:fs/promises';

const files = new Map([
  ['/', 'index.html'], ['/style.css', 'style.css'], ['/app.mjs','app.mjs'], ['/model.mjs','model.mjs'],
  ['/preview.mjs','preview.mjs'], ['/rally-props.json','../unreal/CarSim/Content/Data/rally-props.json'],
  ['/venues.json', '../unreal/CarSim/Content/Data/venues.json'],
  ['/shared-assets.json', '../unreal/CarSim/Content/Data/shared-assets.json']
]);
const types = {png:'image/png',rkm:'application/octet-stream',html:'text/html',css:'text/css',mjs:'text/javascript',json:'application/json'};

export function portNumber(value) {
  if(!/^\d+$/.test(value) || Number(value)<1 || Number(value)>65535) throw Error('Port must be 1 to 65535.');
  return Number(value);
}

export function builder(root) {
  return createServer(async (req,res)=>{
    if(req.method!=='GET') return res.writeHead(405,{Allow:'GET'}).end();
    const path=req.url.split('?')[0];
    res.setHeader('Cache-Control','no-store');
    if(path==='/rallykit.json') {
      res.setHeader('Content-Type','application/json; charset=utf-8');
      try {
        const {files:installed,...library}=await readLibrary(root);
        return res.end(JSON.stringify(library));
      } catch(error) {
        console.warn(error.message);
        return res.end(JSON.stringify({assets:[],warning:'RallyKit unavailable. Reimport the library to restore it.'}));
      }
    }
    const file=files.get(path);
    if(!file && !/^\/rallykit\/[a-f0-9]{64}\.(rkm|png)$/.test(path)) return res.writeHead(404).end();
    try {
      const bytes=file ? await readFile(new URL(file,import.meta.url)) : await readAsset(path,root);
      if(!bytes) return res.writeHead(404).end();
      const type=types[(file||path).split('.').pop()];
      res.writeHead(200,{'Content-Type':file ? type+'; charset=utf-8' : type});
      res.end(bytes);
    } catch {
      res.writeHead(500).end(file ? 'Missing builder file' : 'Missing or damaged RallyKit asset');
    }
  });
}
