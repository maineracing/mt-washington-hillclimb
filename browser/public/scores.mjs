async function api(route,body){
  const options={cache:'no-store',signal:AbortSignal.timeout(10000)}
  if(body)Object.assign(options,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)})
  const response=await fetch('/api/'+route,options)
  if(!response.ok&&response.status!==409)throw Error('Leaderboard unavailable. Please try again.')
  const data=await response.json()
  if(data.error)throw Error(data.error)
  return data
}

export const beginAttempt=()=>api('start',{}).then(data=>data.ticket).catch(()=>null)
export function clockMS(ms){
  const pad=(t,length=2)=>String(t).padStart(length,'0')
  return pad(Math.floor(ms/60000))+':'+pad(Math.floor(ms/1000)%60)+'.'+pad(ms%1000,3)
}

function renderList(container,scores,highlight){
  container.replaceChildren()
  if(!scores.length){
    container.textContent='No times yet. Complete the full climb to set the first record.'
    return
  }
  scores.forEach(({initials,ms},i)=>{
    const row=document.createElement('div')
    row.className='score'+(initials===highlight?' mine':'')
    for(const value of [String(i+1).padStart(2,'0'),initials,clockMS(ms)]){
      const cell=document.createElement('span')
      cell.textContent=value
      row.append(cell)
    }
    container.append(row)
  })
}
export async function showScores(dialog){
  dialog('Leaderboard','<p>Full climb · Top 10 by initials</p><div id="times" role="status">Loading times…</div>',
    [['Back',()=>document.getElementById('panel').close()]])
  const container=document.getElementById('times')
  try{renderList(container,(await api('scores')).scores)}
  catch{
    const retry=document.createElement('button')
    retry.textContent='Try again'
    retry.onclick=()=>showScores(dialog)
    container.textContent='Could not load shared times.'
    container.append(retry)
  }
}

export async function offerScore(panel,run,attempt){
  const form=document.createElement('form')
  form.className='submitScore'
  form.innerHTML='<label for="initials">Initials</label><input id="initials" name="initials" maxlength="3" pattern="[a-zA-Z]{2,3}" placeholder="ABC" required autocapitalize="characters" spellcheck="false" autocomplete="off"><button class="primary">Post time</button><p role="status">Optional · Share 2–3 letters and your time with other players. Only the fastest time per set of initials counts.</p>'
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
      status.textContent=initials+' · '+(result.improved?'Time saved':'Faster or equal time already saved')+' · '+clockMS(result.ms)
      form.replaceChildren(status,list)
      renderList(list,result.scores,initials)
    }catch(e){
      status.textContent=e.message
      btn.disabled=input.disabled=false
    }
  }
}
