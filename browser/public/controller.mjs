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

// Programmatic focus can inherit mouse modality when a player changes devices.
function focusFromPad(field){
  if(!field)return
  field.focus()
  if(document.activeElement!==field||field.classList.contains('pad-focus'))return
  field.classList.add('pad-focus')
  field.addEventListener('blur',()=>field.classList.remove('pad-focus'),{once:true})
}

export function navigate(pad,root){
  const fields=Array.from(root.querySelectorAll('button:not(:disabled),input:not(:disabled)'))
  if(!fields.length)return
  const i=fields.indexOf(document.activeElement),target=fields[i]
  if(target?.tagName==='INPUT'&&(pad.hit(14)||pad.hit(15))){
    // Only create the active letter. Keep a blank third slot optional.
    const chars=target.value.toUpperCase().split('')
    const at=Math.min(2,target.selectionStart)
    chars[at]=String.fromCharCode(65+((chars[at]||'A').charCodeAt(0)-65+(pad.hit(15)?1:25))%26)
    target.value=chars.join('')
    target.setSelectionRange(at,at+1)
    return
  }
  if(pad.hit(0)&&target?.tagName==='INPUT'){
    if(target.selectionStart>=target.value.length&&target.value.length<2){
      target.value+='A'
      target.setSelectionRange(target.value.length-1,target.value.length)
    }else if(target.selectionStart<2){
      const at=target.selectionStart+1
      target.setSelectionRange(at,at+1)
    }else focusFromPad(fields[i+1])
  }else if(pad.hit(0))target?.click()
  else if(pad.hit(12)||pad.hit(13)||pad.hit(14)||pad.hit(15)){
    const step=pad.hit(12)||pad.hit(14)?-1:1
    const next=fields[i<0?0:(i+step+fields.length)%fields.length]
    focusFromPad(next)
    if(next.tagName==='INPUT')next.select()
  }
}
