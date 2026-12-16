import {leaderboard,readEntry} from './leaderboard.mjs'

export function localURL(req){
  const host=req.headers.host
  if(!host||!/^([a-z0-9.-]+|\[[a-f0-9:]+\])(:\d+)?$/i.test(host)||
    !req.url.startsWith('/')||req.url.startsWith('//')||req.url.includes('\\'))return null
  try{return new URL(req.url,'http://'+host)}catch{return null}
}

export async function localAPI(req,res,url,db){
  // Preserve the socket long enough to send 413, without buffering the rest.
  const bytes=await readEntry(req.iterator({destroyOnReturn:false}))
  if(!bytes){
    req.resume()
    res.shouldKeepAlive=false
    return Response.json({error:'Entry too large.'},{status:413})
  }
  if(bytes.length && (req.method==='GET'||req.method==='HEAD'))
    return Response.json({error:'Unexpected body.'},{status:400})
  const body=bytes.length?bytes:undefined
  return leaderboard(new Request(url,{headers:req.headers,method:req.method,body}),db)
}
