import fs from 'node:fs'
import assert from 'node:assert/strict'
import {makeRoad,gates,Run,time,clamp,steeringAssist} from './public/drive.mjs'

const road=makeRoad(JSON.parse(fs.readFileSync(new URL('public/road.json',import.meta.url))))
const dt=1/120
assert.equal(gates.at(-1),11908)
assert.equal(Math.round(road.point(gates.at(-1)).h-road.point(0).h),1426)
assert.equal(time(81.3456),'01:21.345')
for(let m=0;m<=11908;m+=2){
  const p=road.point(m)
  assert.ok(p.w>2.9&&p.w<3.2)
  assert.ok(Math.abs(road.curve(m))<.1)
}
// Exercise the opening left at full throttle with a real key-sized tap.
// This checks driver authority independently of the simulated driver's model.
function openingOffset(direction,level='easy'){
  const run=new Run(road,0,level)
  for(let tick=0;tick<360;tick++){
    const tap=tick>=180&&tick<222
    run.step(dt,1,0,tap?direction:0)
  }
  return run.d
}
const neutral=openingOffset(0)
assert.ok(neutral>1.5&&neutral<2.1,'Hands off should drift wide but stay on the pavement for three seconds')
assert.ok(Math.abs(openingOffset(-1))<.75,'A short left tap should hold the opening line')
assert.ok(openingOffset(1)>neutral+0.8,'The assist should not override countersteering')
assert.ok(steeringAssist(45)<steeringAssist(20))

const medium=openingOffset(0,'medium'),hard=openingOffset(0,'hard')
console.log('Opening offset (m)',{neutral,medium,hard})
assert.ok(neutral<medium&&medium<hard)
assert.ok(steeringAssist(0,'hard')<.03)
assert.throws(()=>new Run(road,0,'invalid'),RangeError)

function simulate(start,steering=true,level='easy'){
  const run=new Run(road,start,level)
  let off=0,topGear=0,target,angle
  for(let i=0;!run.finished&&i<120*1800;i++){
    if(i%6===0){
      // Follow the recommended line with a feed-forward steering input and a
      // small lateral correction. Look 100 metres ahead for braking points.
      const {v,s,d,heading}=run
      const feed=(1-steeringAssist(v,level))*road.curve(s+3)*v*v/Math.min(16,1.4+v*.59)
      angle=clamp(feed-d*.48-heading*3,-1,1)
      target=50
      for(let j=0;j<100;j+=5){
        const curve=Math.abs(road.curve(s+j))
        target=Math.min(target,Math.sqrt(11/Math.max(.00001,curve)+2*9*j))
      }
    }
    run.step(dt,Number(!steering||run.v<target),Number(steering&&run.v>target+1),steering?angle:0)
    if(run.off)off++
    topGear=Math.max(topGear,run.gear+1)
    assert.ok(Number.isFinite(run.s)&&Number.isFinite(run.d)&&run.v>=0)
    assert.ok(run.rpm>=1500&&run.rpm<=9500)
    if(run.s<gates[start])assert.equal(run.elapsed,0)
  }
  assert.ok(run.finished)
  assert.equal(run.s,gates[run.end])
  assert.equal(run.splits.length,start?1:5)
  assert.ok(run.splits.every((t,i)=>t>(i?run.splits[i-1]:0)))
  assert.equal(run.splits.at(-1),run.elapsed)
  const finish=run.elapsed
  run.step(dt,1,0,1)
  run.recover()
  assert.equal(run.elapsed,finish)
  console.log(level,start?'Sector '+start:'Full stage',time(finish),topGear+' gears',Math.round(off*dt)+' s on gravel')
  return finish
}
const full=simulate(0)
for(let i=1;i<=4;i++)simulate(i)
assert.ok(simulate(0,false)>full)
for(const level of ['medium','hard']){
  for(let i=0;i<=4;i++)simulate(i,true,level)
}
const wall=new Run(road,0,'hard')
for(let i=0;i<1200;i++)wall.step(dt,1,0,0)
assert.ok(wall.contact&&wall.v===0&&wall.s<150)
const stoppedAt=wall.s
for(let i=0;i<240;i++)wall.step(dt,1,0,-Math.sign(wall.d))
assert.ok(!wall.contact&&wall.s>stoppedAt)
wall.recover()
assert.equal(wall.level,'hard')
const r=new Run(road)
for(let i=0;i<380;i++)r.step(dt,1,0,0)
const t=r.elapsed,s=r.s
assert.ok(t>0&&r.v>20)
r.recover()
assert.equal(r.elapsed,t+5);assert.equal(r.s,s);assert.equal(r.v,0);assert.equal(r.d,0)
for(let i=0;i<240;i++)r.step(dt,1,0,-1)
assert.ok(r.d<0)
for(let i=0;i<800;i++)r.step(dt,0,1,0)
assert.equal(r.v,0)
for(let i=0;i<500;i++)r.step(dt,1,0,1)
assert.ok(r.d>0)
console.log('Steering, stopping, recovery and timing passed')
