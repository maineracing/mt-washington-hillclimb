import assert from 'node:assert/strict'
import {leaderboard} from './leaderboard.mjs'
import {localDB} from './local-db.mjs'
import {controls} from './public/controller.mjs'
import {clockMS} from './public/scores.mjs'

const db=localDB()
async function call(route,body,status=200){
  const options=body?{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)}:{}
  const res=await leaderboard(new Request('https://race.test/api/'+route,options),db)
  const result=await res.json()
  assert.equal(res.status,status,JSON.stringify(result))
  return result
}
const list=async()=>(await call('scores')).scores
async function run(initials,ms=375123){
  const {ticket}=await call('start',{})
  db.prepare('UPDATE attempts SET started_ms=? WHERE ticket=?').bind(Date.now()-ms,ticket).all()
  return {ticket,initials,splits:[90000,190000,250000,320000,ms],penalty:0}
}
assert.deepEqual(await list(),[])
const full=await run('abc')
for(const invalid of [{initials:'A1'},{initials:'LONG'},{splits:[12340]},{penalty:-5000},{splits:[1,2,3,4,5]}]){
  await call('scores',{...full,...invalid},400)
}
await call('scores',{...full,...await call('start',{})},409)
assert.deepEqual(await list(),[])
assert.equal((await call('scores',full)).improved,true)
await call('scores',full,409)
assert.equal((await call('scores',await run('ABC',390123))).improved,false)
assert.equal((await call('scores',await run('ABC',371123))).improved,true)
assert.deepEqual(await list(),[{initials:'ABC',ms:371123}])
assert.equal(clockMS(371123),'06:11.123')
for(const letter of 'ABCDEFGHIJK')await call('scores',await run('X'+letter,400000-letter.charCodeAt(0)))
const scores=await list()
assert.equal(scores.length,10)
assert.deepEqual(scores.map(row=>row.initials),['ABC','XK','XJ','XI','XH','XG','XF','XE','XD','XC'])
db.close()
console.log('Leaderboard validation, persistence, ordering and top 10 passed')

const pad={index:1,id:'Xbox',mapping:'standard',axes:[.56],buttons:Array.from({length:16},()=>({value:0,pressed:false}))}
pad.buttons[6].value=.25
pad.buttons[7].value=.73
pad.buttons[3].pressed=true
const c=controls([null,pad])
assert.equal(c.gas,.73)
assert.equal(c.brake,.25)
assert.ok(Math.abs(c.steer-.5)<.0001)
assert.ok(c.hit(3))
assert.ok(!controls([pad],c).hit(3))
pad.axes[0]=.1
assert.equal(controls([pad]).steer,0)
assert.equal(controls([{...pad,id:'DualSense'}]).label,'PlayStation')
assert.equal(controls([{...pad,mapping:''}]),null)
assert.equal(controls([null],c),null)
console.log('Standard controller detection, dead zone, triggers and button edges passed')
