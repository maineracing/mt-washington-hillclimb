import {createServer} from 'node:http'
import {readFile} from 'node:fs/promises'
import {localAPI,localURL} from './local-api.mjs'
import {localDB} from './local-db.mjs'

const types={html:'text/html',mjs:'text/javascript',js:'text/javascript',css:'text/css',json:'application/json',png:'image/png',woff2:'font/woff2',bin:'application/octet-stream'}
const port=Number(process.env.PORT??8148)
if(!Number.isInteger(port)||port<1||port>65535)throw Error('Port must be 1 to 65535.')
const db=localDB(new URL('./scores.sqlite',import.meta.url))
createServer(async(req,res)=>{
  try{
    const url=localURL(req)
    if(!url){res.writeHead(400).end();return}
    const allow=url.pathname.startsWith('/api/')?['GET','POST']:['GET','HEAD']
    if(!allow.includes(req.method)){res.writeHead(405,{Allow:allow.join(', ')}).end();return}
    if(url.pathname.startsWith('/api/')){
      const result=await localAPI(req,res,url,db)
      res.writeHead(result.status,Object.fromEntries(result.headers)).end(await result.text())
      return
    }
    const file=url.pathname==='/'?'index.html':url.pathname.slice(1)
    if(!/^(vendor\/)?[\w-][\w.-]*$/.test(file)){res.writeHead(404).end();return}
    const bytes=await readFile(new URL('public/'+file,import.meta.url))
    res.writeHead(200,{'Content-Type':types[file.split('.').pop()]||'text/plain'}).end(bytes)
  }catch(err){
    if(err.code!=='ENOENT')console.error(err)
    res.writeHead(err.code==='ENOENT'?404:500).end()
  }
}).listen(port,'127.0.0.1',()=>console.log('http://127.0.0.1:'+port+'/'))
