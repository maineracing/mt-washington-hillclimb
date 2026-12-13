// Hosted on D1. The local server uses the same SQL against SQLite.
const expiry=24*60*60*1000
const distances=[3020,3190,1880,2202,1616]
const top='SELECT initials, elapsed_ms AS ms FROM best_times ORDER BY elapsed_ms, finished_ms, initials LIMIT 10'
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
  if(request.headers.get('content-type')?.split(';')[0]!=='application/json')return fail('JSON required.',415)
  if(url.pathname==='/api/start'){
    const ticket=crypto.randomUUID()
    await db.batch([
      db.prepare('DELETE FROM attempts WHERE started_ms < ?').bind(now-expiry),
      db.prepare('INSERT INTO attempts VALUES (?,?)').bind(ticket,now)
    ])
    return json({ticket})
  }
  if(url.pathname!=='/api/scores')return fail('Unknown route.',404)
  if(Number(request.headers.get('content-length'))>1024)return fail('Entry too large.',413)
  const body=await request.json().catch(()=>null)
  if(typeof body?.initials!=='string'||!/^[A-Za-z]{2,3}$/.test(body.initials))
    return fail('Use two or three letters.')
  const {ticket,splits,penalty}=body
  const initials=body.initials.toUpperCase()
  if(typeof ticket!=='string'||ticket.length!==36||!Array.isArray(splits)||splits.length!==5||
     !Number.isSafeInteger(penalty)||penalty<0||penalty%5000!==0)
    return fail('A timed full climb is required.')
  // Cumulative milliseconds. Allow for the inside line as well as gearing.
  if(splits.some((t,i)=>!Number.isSafeInteger(t)||t-(splits[i-1]??0)<distances[i]*12)||
     splits[4]-penalty<150000||splits[4]>expiry)
    return fail('Check the full climb and split times.')
  const ms=splits[4]
  // Check and consume the ticket in the same transaction as the best-time
  // comparison. Penalized runs can exceed wall time by five seconds per rejoin.
  const [write,consumed,best,list]=await db.batch([
    db.prepare(`INSERT INTO best_times (initials,elapsed_ms,finished_ms)
      SELECT ?,?,? FROM attempts WHERE ticket=? AND started_ms BETWEEN ? AND ?
      ON CONFLICT(initials) DO UPDATE SET elapsed_ms=excluded.elapsed_ms, finished_ms=excluded.finished_ms
      WHERE excluded.elapsed_ms < best_times.elapsed_ms RETURNING initials`)
      .bind(initials,ms,now,ticket,now-expiry,now-(ms-penalty)+5000),
    db.prepare('DELETE FROM attempts WHERE ticket=? AND started_ms BETWEEN ? AND ? RETURNING ticket').bind(ticket,now-expiry,now-(ms-penalty)+5000),
    db.prepare('SELECT elapsed_ms AS ms FROM best_times WHERE initials=?').bind(initials),
    db.prepare(top)
  ])
  if(!consumed.results.length||!best.results.length||best.results[0].ms>ms)
    return fail('This run could not be verified. Start another full climb.',409)
  return json({improved:!!write.results.length,ms:best.results[0].ms,scores:list.results})
}
