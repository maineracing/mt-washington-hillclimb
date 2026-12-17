import {modes,isMode,modeTitle,points,formatPoints,recoveryLimit,recoverySeconds} from './difficulty.mjs'
import {makeRoad,Run,names,gates,time,clamp} from './drive.mjs'
import {picture,title,software} from './scenery.mjs'
import {beginAttempt,offerScore,showScores} from './scores.mjs'
import {controls,navigate} from './controller.mjs'
import {Engine} from './audio.mjs'
const $=id=>document.getElementById(id)
const panel=$('panel'),engine=new Engine()
const keys=new Set(),touch=new Map()
const views=['chase','far','bumper']
let scene,run,road,hero,mode='menu',camera=0,sound=true,previous=0,accum=0,notice='',until=0
let pad=null,attempt=null,lastHUD=0,level='easy'
const levels=Object.keys(modes)
const penaltyLabel='+'+recoverySeconds+' s'
const rule=recoveryLimit+' rejoins ('+penaltyLabel+' each) · DNF on the fifth'
$('rule').textContent=rule
const bestKey=id=>id==='easy'?'mw.best.1':'mw.best.1.'+id
const bests={easy:[],medium:[],hard:[]}
try{
  const saved=localStorage.getItem('mw.level')
  if(isMode(saved))level=saved
  sound=localStorage.getItem('mw.sound')!=='off'
}catch{}
for(const id of levels){
  try{
    const best=JSON.parse(localStorage.getItem(bestKey(id)))
    if(Array.isArray(best)&&best.length===5&&best.every(t=>Number.isFinite(t)&&t>0))bests[id]=best
  }catch{}
  const button=document.createElement('button')
  button.dataset.level=id
  button.innerHTML=modes[id].label+' <span>'+modes[id].multiplier+'×</span>'
  button.onclick=()=>chooseLevel(id)
  $('difficulty').append(button)
}
function chooseLevel(id){
  if(mode!=='menu')return
  level=id
  try{localStorage.setItem('mw.level',level)}catch{}
  for(const btn of $('difficulty').children)btn.setAttribute('aria-pressed',btn.dataset.level===id)
  const best=bests[id][4]
  $('record').textContent=best?modes[id].label+' best · '+time(best)+' · '+formatPoints(points(id,Math.floor(best*1000)))+' pts':''
}
function stepLevel(delta){
  chooseLevel(levels[(levels.indexOf(level)+delta+levels.length)%levels.length])
}
async function load(file,json=false){
  const response=await fetch(file)
  if(!response.ok)throw new Error(file+' could not load')
  return json?response.json():response.arrayBuffer()
}
let lost=false
const visible=()=>innerWidth>0&&innerHeight>0
function waitForSize(){
  if(visible())return
  return new Promise(resolve=>{
    const check=()=>{
      if(!visible())return
      window.removeEventListener('resize',check)
      resolve()
    }
    window.addEventListener('resize',check)
  })
}
function monitorGraphics(canvas){
  const interruption=document.createElement('dialog')
  interruption.setAttribute('aria-label','Graphics interrupted')
  interruption.textContent='Graphics interrupted. Waiting for the display to return.'
  interruption.oncancel=event=>event.preventDefault()
  document.body.append(interruption)
  canvas.addEventListener('webglcontextlost',event=>{
    event.preventDefault()
    lost=true
    if(mode==='race')pause()
    if(!interruption.open)interruption.showModal()
  })
  canvas.addEventListener('webglcontextrestored',()=>{
    lost=false
    interruption.close()
    resize()
    // Never restart a paused climb without the driver's confirmation.
  })
}
async function init(){
  $('loading').textContent='Loading Auto Road…'
  await waitForSize()
  const [points,img]=await Promise.all([load('road.json',true),picture('midnight'),document.fonts.ready])
  road=makeRoad(points);hero=img
  updateSound()
  await waitForSize()
  let canvas=$('view'),candidate
  try{
    if(canvas.getContext('webgl2',{antialias:true,alpha:false,powerPreference:'high-performance'})){
      const [{world},car,map]=await Promise.all([import('./world.mjs'),load('midnight.bin'),load('terrain.bin')])
      await waitForSize()
      candidate=world(canvas,road,car,map)
      candidate.render(new Run(road),'chase',false)
      scene=candidate
      monitorGraphics(canvas)
    }
  }catch(err){
    console.warn('Switching to Canvas',err)
    try{candidate?.dispose()}catch(cleanup){console.warn(cleanup)}
    const copy=canvas.cloneNode(false)
    canvas.replaceWith(copy)
    canvas=copy
  }
  if(!scene){
    await waitForSize()
    const fallback=await software(canvas,road)
    await waitForSize()
    fallback.render(new Run(road),'chase',false)
    scene=fallback
  }
  $('start').disabled=$('practice').disabled=false
  $('start').onclick=()=>start(0)
  $('practice').onclick=practice
  window.addEventListener('resize',resize)
  menu();$('loading').hidden=true;requestAnimationFrame(frame)
}
function resize(){
  if(!visible()||lost)return
  if(mode==='menu'){
    const scale=Math.min(2,devicePixelRatio,2300/innerWidth)
    $('title').width=innerWidth*scale;$('title').height=innerHeight*scale
    title($('title'),hero)
  }
  scene?.resize()
  if(scene&&mode!=='menu')scene.render(run,views[camera],false)
}
function clearControls(){
  keys.clear();touch.clear()
  document.querySelectorAll('.held').forEach(b=>b.classList.remove('held'))
}
function menu(){
  panel.close();engine.silence();clearControls()
  mode='menu';document.body.className='menu';$('hud').hidden=true
  chooseLevel(level)
  resize()
}
function start(n){
  if(lost||!visible())return
  panel.close();clearControls()
  $('timing').textContent=''
  const current=attempt=n?null:beginAttempt(level)
  current?.then(ticket=>{
    if(attempt===current&&!ticket)$('timing').textContent='Local timing only · Shared scores unavailable'
  })
  run=new Run(road,n,level);mode='race';accum=previous=until=lastHUD=0
  document.body.className='race';$('hud').hidden=false
  $('stage').textContent=n?'Practice · '+names[n]:'Toll House'
  $('raceLevel').textContent=n?modes[run.level].label:modeTitle(run.level)
  $('note').textContent=''
  if(sound)enableSound()
  updateHUD(1)
  document.activeElement?.blur()
}
function dialog(heading,content,actions){
  panel.innerHTML='<h2>'+heading+'</h2>'+content
  for(const [label,fn,css=''] of actions){
    const button=document.createElement('button')
    button.className=css;button.innerHTML=label;button.onclick=fn;panel.append(button)
  }
  if(!panel.open)panel.showModal()
  panel.scrollTop=0
}
const close=()=>panel.close()
function practice(){
  dialog('Sector practice','<p>'+modes[level].label+' · Race from a split to the next gate. Practice is unranked.</p><p>'+rule+'</p>',
    [...[1,2,3,4].map(n=>[names[n]+'<span>'+((gates[n+1]-gates[n])/1000).toFixed(2)+' km</span>',()=>start(n),'row']),['Back',close]])
}
function guide(){
  dialog('Controls',[
    ['Accelerate / brake','W / S  ·  ↑ / ↓'],['Steer','A / D  ·  ← / →'],['Camera','C'],['Rejoin ('+penaltyLabel+')','E'],['Restart','R'],['Pause','Esc / P'],['Sound','M']
  ].map(([name,bind])=>'<div class="row">'+name+'<span>'+bind+'</span></div>').join('')+
    '<p><strong>'+rule+'.</strong> Only using Rejoin after the clock starts counts. Drive back onto the road yourself to avoid a penalty.</p>'+
    '<p>Select difficulty on the title screen with left and right or the bumpers. Medium halves steering help. Hard gives you almost full control and removes automatic centering. If you hit the edge, steer back and accelerate or rejoin.</p><p><strong id="padState">Connect a controller and press a button.</strong></p><p>Steer with the left stick. Accelerate with RT / R2 and brake with LT / L2. Y / △ changes cameras, D-pad up rejoins, X / □ restarts and Menu / Options pauses.</p><p>Use the D-pad and A / × in menus. For initials, cycle letters with left and right. A / × advances. Skip the optional third letter with A / ×, then confirm Post score.</p>',
    [['Back',mode==='paused'?pause:close,'primary']])
}
function pause(){
  if(!['race','paused'].includes(mode))return
  mode='paused';engine.silence();clearControls()
  dialog('Paused','<p>'+(run.start?modes[run.level].label:modeTitle(run.level))+'</p><p>'+names[run.start]+' to '+names[run.end]+' · '+time(run.elapsed)+'</p><p>'+offStatus()+'</p>',
    [['Resume',resume,'primary'],['Restart',()=>start(run.start)],['Controls',guide],['Main menu',menu]])
}
function resume(){
  if(lost||!visible())return
  close();mode='race';previous=0;clearControls()
  if(sound)enableSound()
}
function finish(){
  mode='done';engine.silence();clearControls()
  if(run.dnf){
    attempt=null
    const stage=run.start?'sector':'climb'
    dialog('DNF · Wheel damage',
      '<div class="damage">Did not finish · '+modes[run.level].label+'</div>'+
      '<p>After five timed rejoins, a bent wheel ended your run. Drive back onto the road yourself to save your rejoins.</p>'+
      '<p>No score recorded. Restart the '+stage+' with a repaired car.</p>',
      [['Restart '+stage,()=>start(run.start),'primary'],['Main menu',menu]])
    return
  }
  const high=bests[run.level]
  const record=!run.start&&(!high.length||run.elapsed<high[4])
  let details='<p>'+(record?'Personal best · ':'')+time(run.elapsed)+'</p>'
  if(run.start)details='<p>'+modes[run.level].label+' · Practice</p>'+details
  else details='<div class="finishPoints">'+modeTitle(run.level)+'<strong>'+formatPoints(points(run.level,Math.floor(run.elapsed*1000)))+' pts</strong></div>'+details
  run.splits.forEach((t,i)=>{
    details+='<div class="row">'+names[i+1+run.start]+'<span>'+time(t)+'</span></div>'
  })
  if(run.penalty)details+='<p>Includes '+run.penalty+' seconds for recovery.</p>'
  if(record){
    bests[run.level]=run.splits.slice()
    try{localStorage.setItem(bestKey(run.level),JSON.stringify(bests[run.level]))}catch{}
  }
  dialog(run.start?'Sector complete':'Summit reached',details,
    [['Drive again',()=>start(run.start),run.start?'primary':''],['Main menu',menu]])
  if(!run.start)offerScore(panel,run,attempt)
}
function tell(msg,seconds=2){
  notice=msg;until=performance.now()+seconds*1000
}
function rejoin(){
  if(mode!=='race')return
  run.recover()
  if(run.dnf){finish();return}
  if(run.next===run.start)tell('Rejoined · No penalty',1.4)
  else tell(penaltyLabel+' · '+offStatus(),run.recoveries===recoveryLimit?3:1.5)
}
function changeCamera(){
  if(mode==='race'){camera=(camera+1)%views.length;tell(['Chase','Wide chase','Bumper'][camera],.8)}
}
function updateSound(){
  $('waves').setAttribute('d',sound?'M16 8q4 4 0 8m3-11q7 7 0 14':'M16 9l6 6m-6 0 6-6')
  $('sound').title=sound?'Mute (M)':'Unmute (M)'
  $('sound').setAttribute('aria-label',sound?'Mute':'Unmute')
}
function audioHint(){
  $('audioHint').textContent=sound&&mode==='race'&&engine.ctx?.state==='suspended'
    ?'Tap or press a key for sound':''
}
function enableSound(){
  try{
    engine.start()
    if(engine.ctx)engine.ctx.onstatechange=audioHint
  }catch{sound=false;updateSound()}
  audioHint()
}
for(const event of ['pointerdown','keydown'])window.addEventListener(event,()=>{
  if(mode==='race'&&sound&&engine.ctx?.state==='suspended')enableSound()
})
function toggleSound(){
  sound=!sound;updateSound()
  if(!sound)engine.silence()
  else if(mode==='race')enableSound()
  audioHint()
  try{localStorage.setItem('mw.sound',sound?'on':'off')}catch{}
}
async function fullscreen(){
  try{
    if(document.fullscreenElement)await document.exitFullscreen()
    else await document.documentElement.requestFullscreen()
  }catch{$('full').hidden=true}
}
$('full').hidden=!document.fullscreenEnabled
$('full').onclick=fullscreen
$('sound').onclick=toggleSound
$('camera').onclick=changeCamera
$('guide').onclick=guide
$('board').onclick=()=>showScores(dialog)
$('pause').onclick=pause
$('recover').onclick=rejoin
$('credits').onclick=()=>dialog('Credits',
  '<p>Vehicle Lab · Mount Washington Hillclimb<br>Project Midnight and Auto Road adapted from the Blender and Unreal projects.</p>'+
  '<p>Road © <a href="https://www.openstreetmap.org/copyright" target="_blank" rel="noopener">OpenStreetMap contributors</a>. <a href="road.json" download>Processed alignment</a> under <a href="https://opendatacommons.org/licenses/odbl/1-0/" target="_blank" rel="noopener">ODbL 1.0</a>. Elevation from NH GRANIT lidar.</p>'+
  '<p>Graphics by <a href="vendor/LICENSE" target="_blank">Three.js</a> and Canvas. <a href="vendor/Barlow-OFL.txt" target="_blank">Barlow type family</a>.</p>',[['Back',close]])
panel.addEventListener('cancel',e=>{
  e.preventDefault()
  if(mode==='paused')resume()
  else if(mode==='done')menu()
  else close()
})
window.addEventListener('blur',()=>{if(mode==='race')pause()})
document.addEventListener('visibilitychange',()=>{if(document.hidden&&mode==='race')pause()})
const driveKeys={KeyW:'gas',ArrowUp:'gas',KeyS:'brake',ArrowDown:'brake',KeyA:'left',ArrowLeft:'left',KeyD:'right',ArrowRight:'right',Space:'brake'}
window.addEventListener('keydown',e=>{
  if(!scene||e.ctrlKey||e.altKey||e.metaKey)return
  const k=e.code
  if(panel.open){
    if(!e.repeat&&k==='KeyR'&&mode==='done'&&run.dnf)start(run.start)
    if(!e.repeat&&k==='KeyP'&&mode==='paused')resume()
    return
  }
  if(mode==='race'&&driveKeys[k]){keys.add(k);e.preventDefault();return}
  if(e.repeat)return
  if(k==='KeyM')toggleSound()
  if(k==='KeyF')fullscreen()
  if(mode==='menu'&&(k==='ArrowLeft'||k==='ArrowRight')){
    e.preventDefault()
    stepLevel(k==='ArrowLeft'?-1:1)
    if($('difficulty').contains(e.target))$('difficulty').querySelector('[aria-pressed=true]').focus()
    return
  }
  if(mode==='menu'&&k==='Enter'&&e.target===document.body)start(0)
  if(mode!=='race')return
  if(k==='KeyC')changeCamera()
  if(k==='KeyR')start(run.start)
  if(k==='KeyE')rejoin()
  if(k==='Escape'||k==='KeyP'){e.preventDefault();pause()}
})
window.addEventListener('keyup',e=>keys.delete(e.code))
for(const b of document.querySelectorAll('[data-drive]')){
  b.oncontextmenu=e=>e.preventDefault()
  b.onpointerdown=e=>{
    if(mode!=='race')return
    b.setPointerCapture(e.pointerId);touch.set(e.pointerId,b.dataset.drive)
    b.classList.add('held');e.preventDefault()
  }
  b.onpointerup=b.onpointercancel=b.onlostpointercapture=e=>{
    if(touch.get(e.pointerId)!==b.dataset.drive)return
    touch.delete(e.pointerId)
    if(![...touch.values()].includes(b.dataset.drive))b.classList.remove('held')
  }
}
function input(){
  const held=new Set([...touch.values(),...[...keys].map(k=>driveKeys[k])])
  let steer=Number(held.has('right'))-Number(held.has('left')),gas=+held.has('gas'),brake=+held.has('brake')
  const was=pad
  let status='Connect a controller and press a button.'
  try{
    const pads=navigator.getGamepads?.()||[]
    pad=controls(pads,was)
    if(pad)status=pad.label+' connected'
    else if(!navigator.getGamepads)status='Gamepad access unavailable. Try opening in Chrome.'
    else if(Array.from(pads).some(Boolean))status='This controller has no standard button mapping.'
  }catch{
    pad=null
    status='Gamepad access blocked. Open the game directly in Chrome.'
  }
  if($('padState')&&$('padState').textContent!==status)$('padState').textContent=status
  if(pad?.index!==was?.index){
    $('controller').textContent=pad?status:''
    $('tip').innerHTML=pad?'RT / R2 Accelerate &nbsp; Left stick Steer &nbsp; LT / L2 Brake':'<kbd>W</kbd> Accelerate &nbsp; <kbd>A</kbd> <kbd>D</kbd> Steer &nbsp; <kbd>S</kbd> Brake'
    if(was&&mode==='race'){pause();return [0,0,0]}
  }
  if(pad){
    const {hit}=pad
    if(mode==='race'){
      if(hit(9))pause()
      else if(hit(2))start(run.start)
      else if(hit(3))changeCamera()
      else if(hit(12))rejoin()
      steer=pad.steer||steer
      gas=Math.max(gas,pad.gas);brake=Math.max(brake,pad.brake)
    }else if(mode==='done'&&run.dnf&&hit(2))start(run.start)
    else if(mode==='paused'&&hit(9))resume()
    else if(panel.open){
      if(hit(1))panel.dispatchEvent(new Event('cancel',{cancelable:true}))
      else navigate(pad,panel)
    }else if(mode==='menu'){
      if(hit(4)||hit(5)||hit(14)||hit(15))stepLevel(hit(4)||hit(14)?-1:1)
      else if(hit(3))$('board').click()
      else if(hit(0)&&!$('buttons').contains(document.activeElement))start(0)
      else navigate(pad,$('buttons'))
    }
  }
  return [gas,brake,steer]
}
function map(){
  const g=$('map').getContext('2d')
  const p=road.point(run.s)
  g.clearRect(0,0,300,340);g.lineJoin='round';g.lineCap='round'
  g.beginPath()
  for(let m=-30;m<=170;m+=3){
    const q=road.point(run.s+m),x=q.x-p.x,z=q.z-p.z
    g.lineTo(150+1.9*(Math.cos(p.yaw)*x+Math.sin(p.yaw)*z),270-1.9*(Math.sin(p.yaw)*x-Math.cos(p.yaw)*z))
  }
  g.lineWidth=20;g.strokeStyle='#091422b0';g.stroke()
  g.lineWidth=10;g.strokeStyle='#fff';g.stroke()
  g.save();g.translate(150+run.d*2,270);g.rotate(run.heading)
  g.beginPath();g.moveTo(0,-24);g.lineTo(17,16);g.lineTo(0,10);g.lineTo(-17,16);g.closePath()
  g.lineWidth=5;g.strokeStyle='#151b27';g.stroke();g.fillStyle='#ff6924';g.fill();g.restore()
}
function offStatus(){
  return 'Rejoins '+run.recoveries+'/'+recoveryLimit+(run.recoveries===recoveryLimit?' · Next is DNF':'')
}
function hudText(id,value){
  const field=$(id)
  if(field.textContent!==value)field.textContent=value
}
function updateHUD(now){
  const {s,v,gear,rpm,start,end,elapsed}=run
  hudText('clock',time(elapsed))
  hudText('speed',String(Math.round(v*3.6)))
  hudText('gear',String(gear+1))
  $('rpm').firstElementChild.style.transform='scaleX('+rpm/9500+')'
  $('progress').firstElementChild.style.transform='scaleX('+clamp((s-gates[start])/(gates[end]-gates[start]),0,1)+')'
  $('tip').hidden=run.next>start||v>1
  $('recover').hidden=!run.off
  if(run.off){
    const label=run.next===start?'Rejoin free':run.recoveries===recoveryLimit?'Rejoin · DNF':'Rejoin '+penaltyLabel
    if($('recover').textContent!==label)$('recover').textContent=label
  }
  if($('offs').textContent!==offStatus()){
    $('offs').textContent=offStatus()
    $('offs').classList.toggle('limit',run.recoveries===recoveryLimit)
  }
  hudText('message',now<until?notice:'')
  if(lastHUD===0||now-lastHUD>80){
    lastHUD=now
    $('distance').textContent=((gates[end]-Math.max(s,gates[start]))/1000).toFixed(2)+' km left'
    const note=road.note(s,v)
    const warn=note&&note.speed<v*3.6&&note.dist<Math.max(25,v*2.6)
    $('note').classList.toggle('alert',!!warn)
    $('note').textContent=run.off?'Gravel':note&&s+note.dist<gates[end]?
      note.dir+' '+note.dist+' m  ·  '+note.speed+' km/h':''
    map()
  }
}
function frame(now){
  requestAnimationFrame(frame)
  if(!visible()||lost){previous=0;return}
  const [gas,brake,steer]=input()
  if(mode!=='race')return
  accum+=previous?clamp((now-previous)*.001,0,.2):0
  previous=now
  const next=run.next
  while(accum>=1/120){
    run.step(1/120,gas,brake,steer);accum-=1/120
  }
  if(run.next!==next){
    if(next===run.start)tell('Go!',.75)
    else{
      $('stage').textContent=names[next]
      const high=bests[run.level]
      const crossing=run.splits.at(-1)
      const diff=crossing-high[next-1]
      tell(names[next]+'  '+(high.length&&!run.start?(diff>0?'+':'')+diff.toFixed(2)+' s':time(crossing)))
    }
  }
  scene.render(run,views[camera],brake)
  updateHUD(now)
  if(sound)engine.play(run)
  if(run.finished)finish()
}
function launch(){
  init().catch(err=>{
    console.error(err)
    scene?.dispose?.()
    scene=null
    const retry=document.createElement('button')
    retry.textContent='Try again'
    retry.className='primary'
    retry.onclick=launch
    const loading=$('loading')
    loading.hidden=false
    loading.replaceChildren('Could not load the climb.',retry)
    retry.focus()
  })
}
launch()
