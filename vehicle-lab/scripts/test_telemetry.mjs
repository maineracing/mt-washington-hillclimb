// Test the exact offline viewer model without requiring Unreal or a browser.
// Optionally pass a Test-Drive report directory to audit both Pro brake runs.
import assert from 'node:assert/strict'
import { readFileSync, readdirSync } from 'node:fs'
import { join } from 'node:path'
import { runInNewContext } from 'node:vm'

const viewer = readFileSync(new URL('../web/telemetry.html', import.meta.url), 'utf8')
const model = viewer.match(/<script id="model">([\s\S]*?)<\/script>/)[1]
const { parseSession, sustained, recording, locateRecording, mergeNotebook, setupChanges } =
  runInNewContext(model + '\n;({parseSession,sustained,recording,locateRecording,mergeNotebook,setupChanges})')
// Run the actual playback scheduler without painting or opening a media file.
{
  const elements = new Map()
  const $ = id => {
    if (!elements.has(id)) elements.set(id, {hidden:true, value:'1', before(){}, getContext(){}, replaceChildren(){}})
    return elements.get(id)
  }
  const events = {addEventListener(){}, dispatchEvent(){}}
  const A = {events:[], n:2, x:[0,1], c:{time_s:[20,21]}}
  let frame
  const context = {A, runs:[A], unit:'s', pinned:true, cursor:2, lo:0, hi:1, $, Option, Event,
    document:{createElement:()=>({style:{}})}, window:events, plot:events, xy:events,
    sample:r=>r.x.indexOf(context.cursor), cursorLayer(){}, clamp:(n,l,h)=>Math.max(l,Math.min(h,n)),
    performance:{now:()=>0}, finite:Number.isFinite,
    requestAnimationFrame:fn=>{frame=fn;return 1}, cancelAnimationFrame:()=>{frame=null}}
  function Option(){}
  runInNewContext(readFileSync(new URL('../web/replay.js',import.meta.url),'utf8'),context)
  $('playReplay').onclick()
  assert.equal(context.cursor,0)
  frame(1100)
  assert.equal(context.cursor,1)
  assert.equal(frame,null)
  assert.equal($('playReplay').textContent,'Play')
}
const wheels = ['FL','FR','RL','RR']
const setup = JSON.stringify({setup_revision:1,setup:{car:'670 HP'}})
const row = i => ({
  time_s:i*.05, x_m:i, y_m:0, speed_m_s:20, vx_m_s:20, vy_m_s:0, yaw_deg:0,
  throttle:0, brake:1, steer:0, setup_revision:1, lap:0, recoveries:0,
  ...Object.fromEntries(wheels.map(w=>[w+'_contact',1]))
})
const csv = rows => [Object.keys(rows[0]), ...rows.map(r=>Object.values(r))].join('\n')
const legacy = parseSession('legacy.csv',csv([
  {...row(0),yaw_deg:179}, {...row(1),yaw_deg:-179}, row(10),
  {...row(11),recoveries:1}, {...row(12),setup_revision:2}
])+'\nincomplete',setup)
assert.equal(legacy.runs.length,3)
assert.equal(legacy.skipped,1)
assert.equal(legacy.runs[0].c.yaw_rate_deg_s[1],40)
assert.ok(Number.isNaN(legacy.runs[0].c.long_g[2]))
assert.ok(Number.isNaN(legacy.runs[0].c.lever[0]))
assert.equal(legacy.records.get(1).setup.car,'670 HP')
assert.equal(recording(legacy.runs[0],1).metadata.sim_version,undefined)
const recordedSetup={...JSON.parse(setup),sim_version:'0.24.0',engine_version:'5.8'}
const framesForNote=[0,1,2,3,4].map(i=>({...row(i),step:i+10,venue:'circuit'}))
const sourceRun=parseSession('a.csv',csv(framesForNote),JSON.stringify(recordedSetup)).runs[0]
const link=recording(sourceRun,3)
assert.equal(link.metadata.sim_version,'0.24.0')
assert.equal(link.metadata.engine_version,'5.8')
assert.equal(link.speed_kmh,72)
assert.equal(setupChanges([link,{metadata:{setup:{car:'Lab'}}}])[0],'car   Lab → 670 HP')
assert.equal(setupChanges([link,{metadata:{}}]).length,0)
const trimmedRun=parseSession('a.csv',csv(framesForNote.slice(2))).runs[0]
assert.equal(locateRecording([trimmedRun],link).i,1)
for(const mismatch of [{file:'b.csv'},{step:14},{key:'different'},{time_s:0}]){
  assert.equal(locateRecording([trimmedRun],{...link,...mismatch}),undefined)
}
const note={id:'one',created:'2026-12-14',updated:'2026-12-14',kind:'Simulator',subject:'Braking',
  changes:'Bias',result:'',verdict:'Untested',buildLabel:'test',links:[link]}
const book={format:'vehicle-lab-notes-v1',notes:[note]}
const imported=mergeNotebook([],JSON.parse(JSON.stringify(book)))
assert.equal(imported[0].links[0].metadata.setup.car,'670 HP')
const revised=mergeNotebook(imported,{...book,notes:[{...note,updated:'2026-12-15',result:'Better'}]})
assert.equal(mergeNotebook(revised,book)[0].result,'Better')
assert.equal(revised.length,1)
assert.throws(()=>mergeNotebook(imported,{...book,notes:[{...note,links:[{}]}]}))
assert.throws(()=>mergeNotebook(imported,{notes:[]}))
assert.throws(()=>parseSession('other.csv','time,value\n0,1'))
for(const mode of ['off','virtual','g920']){
  const frames=[0,1,2].map(i=>({...row(i),ffb_source:i?mode:'off',
    ffb_command:i&&mode!=='off'?-.04:'',ffb_motor_request:i&&mode==='g920'?.04:''}))
  const drive=parseSession('feedback.csv',csv(frames)).runs[0]
  assert.equal(drive.feedback,mode==='off'?undefined:mode)
  assert.equal(drive.c.ffb_source,undefined)
  assert.equal(Number.isFinite(drive.c.ffb_motor_request[2]),mode==='g920')
  if(mode!=='off')assert.equal(drive.c.ffb_command[1],-.04)
}

const samples = Array.from({length:16},(_,i)=>({
  ...row(i), step:i+1, dropped:0, handbrake:i>=2&&i<=5?1:0, marker:i===2?7:0,
  RL_slip_ratio:i>=2&&i<=5?-1:0, RR_slip_ratio:i>=3&&i<=5?-1:0,
  RL_slip_deg:-6, RR_slip_deg:4, FL_fx_N:300, FL_fy_N:400, FL_limit_N:1000,
  FL_road_grip:.87, FL_wear_mm:-2.5, FR_road_grip:'',
  long_g:i===12?-8:-.5, lat_g:.3, route_m:i, venue:'winter_pad'
}))
for(let i=9;i<=11;i++)for(const w of wheels)samples[i][w+'_contact']=0
const pro = parseSession('pro.csv',csv(samples),setup).runs[0]
assert.ok(pro.pro && pro.route)
assert.equal(pro.c.FLUse[0],50)
assert.equal(pro.c.FLRoad[0],87)
assert.equal(pro.c.FL_wear_mm[0],-2.5)
assert.ok(Number.isNaN(pro.c.FRRoad[0]))
assert.equal(pro.c.rear[1],6)
assert.equal(pro.events.find(e=>e.type==='lock').i,3)
assert.equal(pro.events.find(e=>e.type==='release').i,6)
assert.equal(pro.events.find(e=>e.type==='mark').label,'Mark 7')
assert.equal(pro.events.find(e=>e.type==='jump').i,9)
assert.equal(pro.events.find(e=>e.type==='land').i,12)
assert.ok(Math.abs(sustained(pro,0,15,true)-.5)<1e-6)
assert.ok(Number.isNaN(sustained(pro,10,15,true)))
samples[14].route_m=3
assert.equal(parseSession('reverse.csv',csv(samples)).runs[0].route,false)
samples.splice(7,1)
assert.equal(parseSession('gap.csv',csv(samples)).runs.length,2)
console.log('PASS legacy and Pro telemetry, filtering, gaps, events, route alignment')

function audit(baseDir, name) {
  const dir=join(baseDir,name,'Saved','Telemetry')
  const raw=readdirSync(dir).find(f=>f.endsWith('.csv.physics.csv'))
  assert.ok(raw,'Run Test-Drive with -ProTelemetry and -Tests brake_turn')
  const driver=raw.replace(/\.physics\.csv$/,'')
  const read=f=>readFileSync(join(dir,f),'utf8')
  const meta=read(driver+'.setups.jsonl')
  const physics=parseSession(raw,read(raw),meta)
  const frames=parseSession(driver,read(driver),meta)
  if(frames.runs[0].c.ffb_command){
    for(const r of frames.runs){
      assert.equal(r.feedback,'virtual')
      assert.ok(r.c.ffb_motor_request.every(Number.isNaN))
      assert.ok(r.c.ffb_command.every(v=>Math.abs(v)<=.5))
    }
    assert.ok(physics.runs.every(r=>r.c.FL_trace_hit.every(v=>v===0||v===1)))
  }
  assert.equal(physics.skipped+frames.skipped,0)
  assert.equal(physics.runs.length,12)
  const markers=[]
  const steps=new Set()
  for(const r of physics.runs) {
    assert.ok(r.n>400)
    assert.equal(physics.records.get(r.rev).venue,r.venue)
    assert.equal(r.c.dropped.at(-1),0)
    assert.ok(r.maxGap<.009)
    for(let i=0;i<r.n;i++) {
      assert.ok(Math.abs(r.c.dt_s[i]-1/120)<1e-6)
      if(i>0)assert.ok(Math.abs(r.c.time[i]-r.c.time[i-1]-r.c.dt_s[i-1])<1e-6)
      steps.add(r.rev+'/'+r.c.step[i])
    }
    const lever=r.events.find(e=>e.type==='lever')
    if(!lever)continue
    const mark=r.events.find(e=>e.type==='mark')
    markers.push(r.c.marker[mark.i])
    const lock=r.events.find(e=>e.type==='lock'&&e.i>=lever.i)
    const release=r.events.find(e=>e.type==='release'&&e.i>lock.i)
    assert.ok(release && r.c.time[lock.i]-r.c.time[lever.i]<.15)
    assert.ok(r.ground[lock.i].every(s=>s===(r.venue==='winter_pad'?'snow':'soil')))
    assert.ok(r.c.RL_brake_Nm[lock.i]>0 && r.c.RR_brake_Nm[lock.i]>0)
    assert.ok(r.c.FLKmh[lock.i]>30 && r.c.FRKmh[lock.i]>30)
    assert.ok(Math.max(...r.c.yaw_rate_deg_s.map(Math.abs))>15)
  }
  assert.deepEqual(markers,[1,2,3,4])
  const driverMarkers=[]
  let links=0
  for(const r of frames.runs) {
    for(const n of r.c.marker)if(n)driverMarkers.push(n)
    for(const step of r.c.physics_step)if(Number.isFinite(step)){
      assert.ok(steps.has(r.rev+'/'+step))
      links++
    }
  }
  assert.ok(links>1000)
  assert.deepEqual(driverMarkers,markers)
  console.log('PASS',name,steps.size,'solver samples and',links,'driver links')
}
if (process.argv[2])for(const name of ['brake_turn','brake_turn_lab'])audit(process.argv[2],name)

const impact='Road/ForestTrunks#3|9000|1.2|-0.5|0|0.1;'
function incidents(speeds, hits={}, rate=20, legacy=false){
  const samples=speeds.map((v,i)=>({...row(i),time_s:i/rate,vx_m_s:v,speed_m_s:v,
    ...(rate===120?{step:i}:{}),...(legacy?{}:{impacts:hits[i]||''})}))
  return parseSession('test.csv',csv(samples),setup).runs.flatMap(r=>r.events.filter(e=>['impact','stop'].includes(e.type)))
}
for(const hz of [20,120]){
  const hit=incidents([20,20,0,0],{2:impact,3:impact},hz)
  assert.equal(hit.length,1)
  assert.match(hit[0].label,/Tree#3.*Front left.*9000/)
  assert.equal(incidents([20,20,0,0],{},hz)[0].type,'stop')
  assert.equal(incidents([20,20,0,0],{3:impact},hz).length,1)
  assert.equal(incidents([20,20,19,18],{1:impact+impact.replace('Trunks','Gate')},hz).length,2)
}
assert.match(incidents([20,0],{},20,true)[0].label,/unavailable/)
assert.equal(incidents([20,0],{},2).length,0)
assert.equal(incidents(Array.from({length:41},(_,i)=>20-i*.5)).length,0)
console.log('PASS impacts and unexplained stops')
