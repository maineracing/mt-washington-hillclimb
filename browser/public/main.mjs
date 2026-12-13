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
let high=[],pad=null,attempt=null,lastHUD=0
try{
  const best=JSON.parse(localStorage.getItem('mw.best.1'))
  if(Array.isArray(best)&&best.length===5&&best.every(t=>Number.isFinite(t)&&t>0))high=best
  sound=localStorage.getItem('mw.sound')!=='off'
}catch{}
async function load(file,json=false){
  const response=await fetch(file)
  if(!response.ok)throw new Error(file+' could not load')
  return json?response.json():response.arrayBuffer()
}
async function init(){
  const [points,img]=await Promise.all([load('road.json',true),picture('midnight'),document.fonts.ready])
  road=makeRoad(points);hero=img
  resize();updateSound()
  $('loading').hidden=true
  let canvas=$('view')
  const gl=canvas.getContext('webgl2',{antialias:true,alpha:false,powerPreference:'high-performance'})
  if(gl){
    try{
      const [{world},car,map]=await Promise.all([import('./world.mjs'),load('midnight.bin'),load('terrain.bin')])
      scene=world(canvas,road,car,map)
      scene.render(new Run(road),'chase',false)
    }catch(err){
      console.warn('Switching to Canvas',err)
      const copy=canvas.cloneNode(false);canvas.replaceWith(copy);canvas=copy
    }
  }
  if(!scene)scene=await software(canvas,road)
  $('start').disabled=$('practice').disabled=false
  $('start').onclick=()=>start(0)
  $('practice').onclick=practice
  window.addEventListener('resize',resize)
  menu();requestAnimationFrame(frame)
}
function resize(){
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
  $('record').textContent=high.length?'Best   '+time(high[4]):''
  resize()
}
function start(n){
  panel.close();clearControls()
  attempt=n?null:beginAttempt()
  run=new Run(road,n);mode='race';accum=previous=until=lastHUD=0
  document.body.className='race';$('hud').hidden=false
  $('stage').textContent=n?'Practice · '+names[n]:'Toll House'
  $('note').textContent=''
  if(sound)engine.start()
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
  dialog('Sector practice','<p>Start at a split and race to the next gate. Practice times stay separate from your full climb.</p>',
    [...[1,2,3,4].map(n=>[names[n]+'<span>'+((gates[n+1]-gates[n])/1000).toFixed(2)+' km</span>',()=>start(n),'row']),['Back',close]])
}
function guide(){
  dialog('Controls',[
    ['Accelerate / brake','W / S  ·  ↑ / ↓'],['Steer','A / D  ·  ← / →'],['Camera','C'],['Rejoin (+5 s)','E'],['Restart','R'],['Pause','Esc / P'],['Sound','M']
  ].map(([name,bind])=>'<div class="row">'+name+'<span>'+bind+'</span></div>').join('')+
    '<p>Cross the line to start the clock. Watch the turn calls for suggested corner speeds. The gearbox shifts automatically.</p><p><strong id="padState">Connect a controller and press a button.</strong></p><p>Steer with the left stick. Accelerate with RT / R2 and brake with LT / L2. Y / △ changes cameras, D-pad up rejoins, X / □ restarts and Menu / Options pauses.</p><p>Use the D-pad and A / × in menus. For initials, cycle letters with left and right, then advance with A / ×.</p>',
    [['Back',mode==='paused'?pause:close,'primary']])
}
function pause(){
  if(!['race','paused'].includes(mode))return
  mode='paused';engine.silence();clearControls()
  dialog('Paused','<p>'+names[run.start]+' to '+names[run.end]+' · '+time(run.elapsed)+'</p>',
    [['Resume',resume,'primary'],['Restart',()=>start(run.start)],['Controls',guide],['Main menu',menu]])
}
function resume(){
  close();mode='race';previous=0;clearControls()
  if(sound)engine.start()
}
function finish(){
  mode='done';engine.silence();clearControls()
  const record=!run.start&&(!high.length||run.elapsed<high[4])
  let details='<p>'+(record?'Personal best · ':'')+time(run.elapsed)+'</p>'
  run.splits.forEach((t,i)=>{
    details+='<div class="row">'+names[i+1+run.start]+'<span>'+time(t)+'</span></div>'
  })
  if(run.penalty)details+='<p>Includes '+run.penalty+' seconds for recovery.</p>'
  if(record){
    high=run.splits.slice()
    try{localStorage.setItem('mw.best.1',JSON.stringify(high))}catch{}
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
  run.recover();tell(run.next>run.start?'Rejoined  +5 s':'Rejoined',1.4)
}
function changeCamera(){
  if(mode==='race'){camera=(camera+1)%views.length;tell(['Chase','Wide chase','Bumper'][camera],.8)}
}
function updateSound(){
  $('waves').setAttribute('d',sound?'M16 8q4 4 0 8m3-11q7 7 0 14':'M16 9l6 6m-6 0 6-6')
  $('sound').title=sound?'Mute (M)':'Unmute (M)'
  $('sound').setAttribute('aria-label',sound?'Mute':'Unmute')
}
function toggleSound(){
  sound=!sound;updateSound()
  if(!sound)engine.silence()
  else if(mode==='race')engine.start()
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
    if(!e.repeat&&k==='KeyP'&&mode==='paused')resume()
    return
  }
  if(mode==='race'&&driveKeys[k]){keys.add(k);e.preventDefault();return}
  if(e.repeat)return
  if(k==='KeyM')toggleSound()
  if(k==='KeyF')fullscreen()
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
    b.setPointerCapture(e.pointerId);touch.set(e.pointerId,b.dataset.drive)
    b.classList.add('held');e.preventDefault()
  }
  b.onlostpointercapture=e=>{touch.delete(e.pointerId);b.classList.remove('held')}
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
    }else if(mode==='paused'&&hit(9))resume()
    else if(panel.open){
      if(hit(1))panel.dispatchEvent(new Event('cancel',{cancelable:true}))
      else navigate(pad,panel)
    }else if(mode==='menu'){
      if(hit(3))$('board').click()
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
function updateHUD(now){
  const {s,v,gear,rpm,start,end,elapsed}=run
  $('clock').textContent=time(elapsed)
  $('speed').textContent=Math.round(v*3.6)
  $('gear').textContent=gear+1
  $('rpm').firstElementChild.style.transform='scaleX('+rpm/9500+')'
  $('progress').firstElementChild.style.transform='scaleX('+clamp((s-gates[start])/(gates[end]-gates[start]),0,1)+')'
  $('tip').hidden=run.next>start||v>1
  $('recover').hidden=!run.off
  $('message').textContent=now<until?notice:''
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
      const diff=run.elapsed-high[next-1]
      tell(names[next]+'  '+(high.length&&!run.start?(diff>0?'+':'')+diff.toFixed(2)+' s':time(run.elapsed)))
    }
  }
  scene.render(run,views[camera],brake)
  updateHUD(now)
  if(sound)engine.play(run)
  if(run.finished)finish()
}
init().catch(err=>{
  $('loading').hidden=false;$('loading').textContent='Could not load the climb. Reload to try again.'
  console.error(err)
})
