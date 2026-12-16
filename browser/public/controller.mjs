export function bindDrivingControls(root,touch,isRacing){
  // Keep pointer input for simultaneous steering and pedals. Safari also
  // sends native touch and gesture events that can zoom the viewport.
  function preventZoom(e){
    if(!e.cancelable||!isRacing())return
    if(e.type.startsWith('gesture')||e.target.closest('#touch, #view')||
       (e.type==='touchmove'&&e.touches.length>1))e.preventDefault()
  }
  for(const type of ['touchstart','touchmove','touchend','gesturestart','gesturechange']){
    root.addEventListener(type,preventZoom,{capture:true,passive:false})
  }
  for(const b of root.querySelectorAll('[data-drive]')){
    const action=b.dataset.drive
    b.oncontextmenu=e=>e.preventDefault()
    b.onpointerdown=e=>{
      if(!isRacing())return
      b.setPointerCapture(e.pointerId)
      touch.set(e.pointerId,action)
      b.classList.add('held')
      e.preventDefault()
    }
    b.onpointerup=b.onpointercancel=b.onlostpointercapture=e=>{
      if(touch.get(e.pointerId)!==action)return
      touch.delete(e.pointerId)
      if(!Array.from(touch.values()).includes(action))b.classList.remove('held')
    }
  }
}

// Standard Gamepad API layout. Nonstandard devices can have different axes
// and pedals, so they must not silently drive the car.
export function controls(pads,previous){
  const standard=Array.from(pads).filter(p=>p&&p.connected!==false&&p.mapping==='standard'&&p.axes.length&&p.buttons.length>=16)
  const pad=standard.find(p=>p.index===previous?.index)||standard[0]
  if(!pad)return null
  const pressed=pad.buttons.map(b=>b.pressed)
  const axis=pad.axes[0]
  return {
    index:pad.index,pressed,
    label:/dualshock|dualsense|playstation|wireless controller.*054c/i.test(pad.id)?'PlayStation':/xbox|xinput/i.test(pad.id)?'Xbox':'Gamepad',
    hit:i=>pressed[i]&&!(previous?.index===pad.index&&previous.pressed[i]),
    steer:Math.abs(axis)>.12?Math.sign(axis)*(Math.abs(axis)-.12)/.88:0,
    gas:pad.buttons[7].value,brake:pad.buttons[6].value
  }
}

export function navigate(pad,root){
  const fields=Array.from(root.querySelectorAll('button:not(:disabled),input:not(:disabled)'))
  if(!fields.length)return
  const i=fields.indexOf(document.activeElement),target=fields[i]
  if(target?.tagName==='INPUT'&&(pad.hit(14)||pad.hit(15))){
    // Left and right cycle the active letter. A advances through three slots.
    const chars=target.value.padEnd(3,'A').split('')
    const at=Math.min(2,target.selectionStart)
    chars[at]=String.fromCharCode(65+(chars[at].charCodeAt(0)-65+(pad.hit(15)?1:25))%26)
    target.value=chars.join('')
    target.setSelectionRange(at,at+1)
    return
  }
  if(pad.hit(0)&&target?.tagName==='INPUT'){
    if(target.value.length===3&&target.selectionStart<2){
      const at=target.selectionStart+1
      target.setSelectionRange(at,at+1)
    }else fields[i+1]?.focus()
  }else if(pad.hit(0))target?.click()
  else if(pad.hit(12)||pad.hit(13)||pad.hit(14)||pad.hit(15)){
    const step=pad.hit(12)||pad.hit(14)?-1:1
    const next=fields[i<0?0:(i+step+fields.length)%fields.length]
    next.focus()
    if(next.tagName==='INPUT')next.select()
  }
}
