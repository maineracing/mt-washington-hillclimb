import {createServer} from 'node:http'
import {readFile} from 'node:fs/promises'
import {leaderboard} from './leaderboard.mjs'
import {localDB} from './local-db.mjs'

const types={html:'text/html',mjs:'text/javascript',js:'text/javascript',css:'text/css',json:'application/json',png:'image/png',woff2:'font/woff2',bin:'application/octet-stream'}
const port=Number(process.env.PORT||8148)
const db=localDB(new URL('./scores.sqlite',import.meta.url))
createServer(async(req,res)=>{
  try{
    const url=new URL(req.url,'http://'+req.headers.host)
    if(url.pathname.startsWith('/api/')){
      let body=''
      for await(const chunk of req){
        body+=chunk
        if(body.length>1024){res.writeHead(413).end();return}
      }
      const result=await leaderboard(new Request(url,{headers:req.headers,method:req.method,body:body||undefined}),db)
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
