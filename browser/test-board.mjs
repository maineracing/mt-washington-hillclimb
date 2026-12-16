import assert from 'node:assert/strict'
import {DatabaseSync} from 'node:sqlite'
import {readFileSync} from 'node:fs'
import {leaderboard} from './leaderboard.mjs'
import {localDB} from './local-db.mjs'
import {bindDrivingControls,controls} from './public/controller.mjs'
import {points} from './public/difficulty.mjs'
import {clockMS} from './public/scores.mjs'

// An upgrade must keep both existing records and runs already in progress.
const legacy=new DatabaseSync(':memory:')
const migrate=name=>legacy.exec(readFileSync(new URL('./drizzle/'+name,import.meta.url),'utf8'))
migrate('0001_scores.sql')
legacy.exec("INSERT INTO attempts VALUES ('old',1); INSERT INTO best_times VALUES ('OLD',360000,2)")
migrate('0002_difficulty.sql')
assert.equal(legacy.prepare("SELECT difficulty FROM attempts WHERE ticket='old' AND started_ms=1").get().difficulty,'easy')
assert.equal(legacy.prepare("SELECT difficulty FROM best_times WHERE initials='OLD' AND elapsed_ms=360000 AND finished_ms=2").get().difficulty,'easy')
legacy.close()
console.log('Earlier runs and records preserved as Easy')

const db=localDB()
async function call(route,body,status=200){
  const options=body?{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)}:{}
  const res=await leaderboard(new Request('https://race.test/api/'+route,options),db)
  const result=await res.json()
  assert.equal(res.status,status,JSON.stringify(result))
  return result
}
const list=async()=>(await call('scores')).scores
async function run(initials,ms=375123,difficulty='easy'){
  const {ticket}=await call('start',{difficulty})
  db.prepare('UPDATE attempts SET started_ms=? WHERE ticket=?').bind(Date.now()-ms,ticket).all()
  return {ticket,initials,splits:[90000,190000,250000,320000,ms],penalty:0}
}
assert.deepEqual(await list(),[])
const full=await run('abc')
for(const invalid of [{initials:'A1'},{initials:'LONG'},{splits:[12340]},{penalty:-5000},{penalty:25000},{penalty:5500},{splits:[1,2,3,4,5]}]){
  await call('scores',{...full,...invalid},400)
}
await call('scores',{...full,...await call('start',{})},409)
assert.deepEqual(await list(),[])
assert.equal((await call('scores',{...full,penalty:20000})).improved,true)
await call('scores',full,409)
assert.equal((await call('scores',await run('ABC',390123))).improved,false)
assert.equal((await call('scores',await run('ABC',371123))).improved,true)
assert.deepEqual(await list(),[{initials:'ABC',ms:371123,difficulty:'easy',points:points('easy',371123)}])
for(const difficulty of ['invalid','__proto__',null,0])await call('start',{difficulty},400)
assert.equal(points('easy',360000),10000)
assert.equal(points('medium',360000),12500)
assert.equal(points('hard',360000),15000)
const changed=await call('scores',{...await run('ABC',360000),difficulty:'hard',points:999999})
assert.equal(changed.points,10000)
assert.equal(changed.difficulty,'easy')
const better=await call('scores',await run('ABC',400000,'hard'))
assert.equal(better.improved,true)
assert.equal(better.points,13500)
assert.equal(better.ms,400000)
assert.equal((await call('scores',await run('ABC',360000,'medium'))).improved,false)
const tied=await call('scores',await run('TT',450000,'medium'))
assert.equal(tied.points,10000)
await call('scores',await run('EE',360000))
assert.deepEqual((await list()).map(r=>r.initials),['ABC','EE','TT'])
db.prepare("DELETE FROM best_times WHERE initials IN ('TT','EE')").all()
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

// Simulate Safari's parallel pointer, touch and gesture streams.
const root=new EventTarget(),active=new Map()
const button=drive=>({dataset:{drive},setPointerCapture(){},classList:{add(){},remove(){}}})
const gas=button('gas'),left=button('left')
let racing=true
root.querySelectorAll=()=>[gas,left]
bindDrivingControls(root,active,()=>racing)
function blocked(type,drive=true,fingers=1){
  root.closest=()=>drive
  const event=new Event(type,{cancelable:true})
  event.touches={length:fingers}
  root.dispatchEvent(event)
  return event.defaultPrevented
}
const finger=pointerId=>({pointerId,preventDefault(){}})
gas.onpointerdown(finger(1))
for(let id=2;id<=5;id++){
  left.onpointerdown(finger(id))
  assert.deepEqual([...active.values()],['gas','left'])
  assert.ok(blocked('touchstart',true,2)&&blocked('touchend'))
  left.onpointerup(finger(id))
  assert.deepEqual([...active.values()],['gas'])
}
assert.ok(blocked('gesturestart',false)&&blocked('gesturechange',false))
assert.ok(blocked('touchmove',false,2))
assert.ok(!blocked('touchstart',false)&&!blocked('touchend',false))
gas.onpointercancel(finger(1))
assert.equal(active.size,0)
racing=false
assert.ok(!blocked('gesturestart')&&!blocked('touchmove',true,2))
console.log('Repeated steering taps, simultaneous pedals, gesture cancellation and menu input passed')
