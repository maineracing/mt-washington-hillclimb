import {createServer} from 'node:http';
import {readLibrary} from './library.mjs';
import {readFile} from 'node:fs/promises';

const files = new Map([
  ['/', 'index.html'], ['/style.css', 'style.css'], ['/app.mjs','app.mjs'], ['/model.mjs','model.mjs'],
  ['/preview.mjs','preview.mjs'], ['/rally-props.json','../unreal/CarSim/Content/Data/rally-props.json'],
  ['/venues.json', '../unreal/CarSim/Content/Data/venues.json'],
  ['/shared-assets.json', '../unreal/CarSim/Content/Data/shared-assets.json']
]);
let models=new Map();
const types = {png:'image/png',rkm:'application/octet-stream',html:'text/html', css:'text/css', mjs:'text/javascript', json:'application/json'};
const port = Number(process.env.PORT || 8150);
createServer(async (req, res) => {
  if(req.method==='GET' && req.url==='/rallykit.json') {
    res.writeHead(200,{'Content-Type':'application/json','Cache-Control':'no-store'});
    try {
      const {files:installed,...library}=await readLibrary();
      models=installed;
      return res.end(JSON.stringify(library));
    } catch(error) {
      console.warn(error.message);
      models.clear();
      return res.end(JSON.stringify({assets:[],warning:'RallyKit unavailable. Reimport the library to restore it.'}));
    }
  }
  const local=models.get(req.url);
  const file = local || files.get(req.url);
  if (req.method !== 'GET' || !file) return res.writeHead(404).end();
  try {
    const bytes = await readFile(local || new URL(file, import.meta.url));
    res.writeHead(200, {'Content-Type': types[file.split('.').pop()]+'; charset=utf-8', 'Cache-Control':'no-store'});
    res.end(bytes);
  } catch {
    res.writeHead(500).end('Missing builder file');
  }
}).listen(port, '127.0.0.1', () => console.log('Venue Builder at http://127.0.0.1:'+port+'/'));
