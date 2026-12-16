import {modes,isMode,scoreBase,recoveryLimit,recoverySeconds} from './public/difficulty.mjs'
// Hosted on D1. The local server uses the same SQL against SQLite.
const expiry=24*60*60*1000
export const entryBytes=1024
// Global admission bounds for this casual board. No client identifiers are retained.
export const maxRecentStarts=120, maxOutstanding=10000

// Count octets before decoding. A multibyte character may span two chunks.
export async function readEntry(stream){
  const bytes=new Uint8Array(entryBytes)
  let used=0
  if(stream)for await(const chunk of stream){
    if(chunk.byteLength>entryBytes-used)return null
    bytes.set(chunk,used)
    used+=chunk.byteLength
  }
  return bytes.subarray(0,used)
}
const recoveryMS=recoverySeconds*1000
const distances=[3020,3190,1880,2202,1616]
// Generate SQL from the same fixed multipliers the finish screen uses.
// All prefixes and mode names below come from the application, never a request.
function scoreSQL(prefix=''){
  const cases=Object.entries(modes).map(([level,mode])=>
    `WHEN '${level}' THEN ${scoreBase*mode.multiplier}.0`).join(' ')
  return `CAST(ROUND((CASE ${prefix}difficulty ${cases} END)/${prefix}elapsed_ms) AS INTEGER)`
}
const record=`SELECT initials,elapsed_ms AS ms,difficulty,${scoreSQL()} AS points FROM best_times`
const top=record+' ORDER BY points DESC, elapsed_ms, finished_ms, initials LIMIT 10'
const json=(data,status=200)=>Response.json(data,{status,headers:{'Cache-Control':'no-store'}})
const fail=(error,status=400)=>json({error},status)

export async function leaderboard(request,db){
  const url=new URL(request.url),now=Date.now()
  if(!db)return fail('Leaderboard unavailable.',503)
  if(url.pathname==='/api/scores'&&request.method==='GET'){
    const {results}=await db.prepare(top).all()
    return json({scores:results})
  }
  if(request.method!=='POST')return fail('Unknown route.',404)
  const origin=request.headers.get('origin')
  if(origin&&origin!==url.origin)return fail('Use the game page to post a time.',403)
  if(request.headers.get('content-type')?.split(';')[0].trim().toLowerCase()!=='application/json')return fail('JSON required.',415)
  if(Number(request.headers.get('content-length'))>entryBytes)return fail('Entry too large.',413)
  let body
  try{
    const bytes=await readEntry(request.body)
    if(!bytes)return fail('Entry too large.',413)
    body=JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(bytes))
  }catch{return fail('Invalid JSON.')}
  if(url.pathname==='/api/start'){
    if(!body||typeof body!=='object'||Array.isArray(body))return fail('Invalid start.')
    const level=body.difficulty===undefined?'easy':body.difficulty
    if(!isMode(level))return fail('Unknown difficulty.')
    const ticket=crypto.randomUUID()
    // Expire and conditionally insert in the same transaction. Never evict a live ticket.
    const [,insert]=await db.batch([
      db.prepare('DELETE FROM attempts WHERE started_ms < ?').bind(now-expiry),
      db.prepare('INSERT INTO attempts (ticket,started_ms,difficulty) SELECT ?,?,? '+
        'WHERE (SELECT COUNT(*) FROM attempts WHERE started_ms>?) < ? '+
        'AND (SELECT COUNT(*) FROM attempts) < ? RETURNING ticket')
        .bind(ticket,now,level,now-60000,maxRecentStarts,maxOutstanding)
    ])
    return insert.results.length?json({ticket}):fail('Start limit reached. Try again later.',429)
  }
  if(url.pathname!=='/api/scores')return fail('Unknown route.',404)
  if(typeof body?.initials!=='string'||!/^[A-Za-z]{2,3}$/.test(body.initials))
    return fail('Use two or three letters.')
  const {ticket,splits,penalty}=body
  const initials=body.initials.toUpperCase()
  if(typeof ticket!=='string'||ticket.length!==36||!Array.isArray(splits)||splits.length!==5||
     !Number.isSafeInteger(penalty)||penalty<0||penalty%recoveryMS!==0||penalty>recoveryLimit*recoveryMS)
    return fail('A timed full climb is required.')
  // Cumulative milliseconds. Allow for the inside line as well as gearing.
  if(splits.some((t,i)=>!Number.isSafeInteger(t)||t-(splits[i-1]??0)<distances[i]*12)||
     splits[4]-penalty<150000||splits[4]>expiry)
    return fail('Check the full climb and split times.')
  const ms=splits[4]
  // Check and consume the ticket in the same transaction as the best-time
  // comparison. Penalized runs can exceed wall time by five seconds per rejoin.
  const [write,consumed,best,list]=await db.batch([
    db.prepare(`INSERT INTO best_times (initials,elapsed_ms,finished_ms,difficulty)
      SELECT ?,?,?,difficulty FROM attempts WHERE ticket=? AND started_ms BETWEEN ? AND ?
      ON CONFLICT(initials) DO UPDATE SET elapsed_ms=excluded.elapsed_ms,
        finished_ms=excluded.finished_ms, difficulty=excluded.difficulty
      WHERE (${scoreSQL('excluded.')},-excluded.elapsed_ms) >
            (${scoreSQL('best_times.')},-best_times.elapsed_ms) RETURNING initials`)
      .bind(initials,ms,now,ticket,now-expiry,now-(ms-penalty)+5000),
    db.prepare('DELETE FROM attempts WHERE ticket=? AND started_ms BETWEEN ? AND ? RETURNING ticket').bind(ticket,now-expiry,now-(ms-penalty)+5000),
    db.prepare(record+' WHERE initials=?').bind(initials),
    db.prepare(top)
  ])
  if(!consumed.results.length||!best.results.length)
    return fail('This run could not be verified. Start another full climb.',409)
  return json({improved:!!write.results.length,...best.results[0],scores:list.results})
}
