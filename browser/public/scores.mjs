import {modes,isMode,formatPoints} from './difficulty.mjs'
const unavailable='Leaderboard unavailable. Please try again.'
const validation=new Set([
  'Use the game page to post a time.', 'Entry too large.', 'Unknown difficulty.',
  'Start limit reached. Try again later.', 'Use two or three letters.',
  'A timed full climb is required.', 'Check the full climb and split times.',
  'This run could not be verified. Start another full climb.'
])
function validScore(row){
  return typeof row?.initials==='string'&&/^[A-Z]{2,3}$/.test(row.initials)&&
    Number.isSafeInteger(row.ms)&&row.ms>0&&Number.isSafeInteger(row.points)&&row.points>=0&&
    typeof row.difficulty==='string'
}
const label=level=>isMode(level)?modes[level].label:'Unknown'
async function api(route,body){
  let response,data
  try{
    const options={cache:'no-store',signal:AbortSignal.timeout(10000)}
    if(body)Object.assign(options,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)})
    response=await fetch('/api/'+route,options)
    data=await response.json()
  }catch{throw Error(unavailable)}
  if(!response.ok)throw Error(response.status<500&&validation.has(data?.error)?data.error:unavailable)
  if(route==='start'){
    if(typeof data?.ticket!=='string'||data.ticket.length!==36)throw Error(unavailable)
  }else if(!Array.isArray(data?.scores)||data.scores.length>10||!data.scores.every(validScore)||
    (body&&(!validScore(data)||typeof data.improved!=='boolean')))throw Error(unavailable)
  return data
}

export const beginAttempt=difficulty=>api('start',{difficulty}).then(data=>data.ticket).catch(()=>null)
export function clockMS(ms){
  const pad=(t,length=2)=>String(t).padStart(length,'0')
  return pad(Math.floor(ms/60000))+':'+pad(Math.floor(ms/1000)%60)+'.'+pad(ms%1000,3)
}

function renderList(container,scores,highlight){
  container.replaceChildren()
  if(!scores.length){
    container.textContent='No scores yet. Complete the full climb to set the first record.'
    return
  }
  const header=document.createElement('div')
  header.className='score labels'
  header.innerHTML='<span>#</span><span>ID</span><span>Mode</span><span>Time</span><span>Points</span>'
  container.append(header)
  scores.forEach(({initials,ms,difficulty,points},i)=>{
    const row=document.createElement('div')
    row.className='score'+(initials===highlight?' mine':'')
    for(const value of [String(i+1).padStart(2,'0'),initials,label(difficulty),clockMS(ms),formatPoints(points)]){
      const cell=document.createElement('span')
      cell.textContent=value
      row.append(cell)
    }
    container.append(row)
  })
}
export async function showScores(dialog){
  dialog('Leaderboard','<p>Top 10 · Best score per set of initials</p><p class="scoreHelp">Faster climbs earn more points. A six-minute run earns 10,000 points on Easy, 12,500 on Medium and 15,000 on Hard. Recovery time counts.</p><div id="times" role="status">Loading scores…</div>',
    [['Back',()=>document.getElementById('panel').close()]])
  const container=document.getElementById('times')
  try{renderList(container,(await api('scores')).scores)}
  catch{
    const retry=document.createElement('button')
    retry.textContent='Try again'
    retry.onclick=()=>showScores(dialog)
    container.textContent='Could not load shared scores.'
    container.append(retry)
  }
}

export async function offerScore(panel,run,attempt){
  const form=document.createElement('form')
  form.className='submitScore'
  form.innerHTML='<label for="initials">Initials</label><input id="initials" name="initials" maxlength="3" pattern="[a-zA-Z]{2,3}" placeholder="ABC" required autocapitalize="characters" spellcheck="false" autocomplete="off"><button class="primary">Post score</button><p role="status">Optional · Share 2–3 letters, mode, time and points. Your highest score counts.</p>'
  panel.querySelector('button').before(form)
  const input=form.elements.initials,btn=form.querySelector('button'),status=form.querySelector('p')
  input.oninput=()=>{input.value=input.value.replace(/[^a-z]/gi,'').toUpperCase()}
  btn.disabled=true
  const ticket=await attempt
  if(!ticket){
    form.replaceChildren(status)
    status.textContent='Shared timing was unavailable at the start. This run stays on this device.'
    return
  }
  btn.disabled=false
  form.onsubmit=async event=>{
    event.preventDefault()
    if(btn.disabled)return
    btn.disabled=input.disabled=true
    const initials=input.value.toUpperCase()
    status.textContent='Posting…'
    try{
      const result=await api('scores',{ticket,initials,splits:run.splits.map(t=>Math.floor(t*1000)),penalty:run.penalty*1000})
      const list=document.createElement('div')
      status.textContent=initials+' · '+(result.improved?'Score saved':'Best score kept')+' · '+formatPoints(result.points)+' pts · '+label(result.difficulty)
      form.replaceChildren(status,list)
      renderList(list,result.scores,initials)
    }catch(e){
      status.textContent=e.message
      btn.disabled=input.disabled=false
    }
  }
}
