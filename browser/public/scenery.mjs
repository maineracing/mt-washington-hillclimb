import {gates,clamp,gateOffset} from './drive.mjs'
export async function picture(name){
  const img=new Image();img.src=name+'.png';await img.decode()
  return img
}
function surface(w,h) {
  const c=document.createElement('canvas')
  c.width=w;c.height=h
  return c.getContext('2d')
}
function poly(g,color,...points) {
  g.fillStyle=color;g.beginPath()
  for(let i=0;i<points.length;i+=2)g.lineTo(points[i],points[i+1])
  g.closePath();g.fill()
}
function gradient(g,h,stops) {
  const grad=g.createLinearGradient(0,0,0,h)
  stops.forEach(([y,col])=>grad.addColorStop(y,col))
  return grad
}
function random(seed) {
  return ()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296)
}
function fir(g,x,y,h,color,rand){
  const w=h*(.11+rand()*.08)
  g.fillStyle=color;g.fillRect(x-h*.008,y-h*.86,h*.016,h*.88)
  for(let j=0;j<21;j++){
    const t=j/21,top=y-h+t*h*.77,r=w*(.09+t*.94)*(.65+rand()*.46)
    for(let side of [-1,1]){
      const a=x+side*r,b=top+h*(.13+rand()*.065)
      poly(g,color,x,top,a,b,x+side*r*.45,b-h*.017,a+side*r*.14,b+h*.027,x,b-h*.024)
    }
  }
}
function panorama(w,h,menu) {
  const g=surface(w,h),rnd=random(125)
  const sky=gradient(g,h,[[0,'#31678a'],[.24,'#9bb5be'],[.42,'#ffd69d'],[.53,'#fda775'],[1,'#526576']])
  g.fillStyle=sky;g.fillRect(0,0,w,h)
  const sx=w*.811,sy=h*.258
  for(let i=0;i<50;i++){
    const x=rnd()*w,y=rnd()*h*.31,l=(.015+rnd()*.11)*w
    for(let j=0;j<22;j++){
      const f=rnd()-.5
      g.fillStyle='rgba(255,226,200,.048)'
      g.beginPath();g.ellipse(x+f*l*2,y-f*h*.01+rnd()*h*.012,l*(.15+rnd()*.37),h*.009*rnd(),-.035,0,7);g.fill()
    }
  }
  const glow=g.createRadialGradient(sx,sy,h*.04,sx,sy,h*.52)
  glow.addColorStop(0,'#fffcc8');glow.addColorStop(.21,'#ffce87be');glow.addColorStop(1,'#ff993700')
  g.fillStyle=glow;g.fillRect(0,0,w,h)
  g.fillStyle='#fffdee';g.beginPath();g.arc(sx,sy,h*.05,0,7);g.fill()
  // Generate successively finer ridgelines, and facet the exposed granite.
  function ridge(ctrl,top,bottom,trees,rough,crags=false){
    const profile=[]
    function segment(x,a,y,b,amp){
      if(y-x<=2){profile.push([x,a]);return}
      const m=(x+y)/2,n=(a+b)/2+(rnd()-.5)*amp
      segment(x,a,m,n,amp*.6);segment(m,n,y,b,amp*.6)
    }
    for(let i=1;i<ctrl.length;i++)segment(ctrl[i-1][0]*w,ctrl[i-1][1]*h,ctrl[i][0]*w,ctrl[i][1]*h,h*rough)
    poly(g,gradient(g,h,[[.2,top],[.68,bottom]]),0,h,...profile.flat(),w,h)
    if(crags)for(let i=4;i<profile.length;i+=4){
      const [x,y]=profile[i],[x0,y0]=profile[i-4],t=rnd()*.13*h
      poly(g,y>y0?'#ffd6ac36':'#1a354a42',x0,y0,x,y,x-t*.45,y+t)
    }
    if(trees)for(let i=0;i<profile.length;i+=2){
      const [x,y]=profile[i];fir(g,x,y+6,h*trees*(.25+.8*rnd()),top,rnd)
    }
  }
  ridge([[0,.3],[.31,.17],[.5,.36],[.69,.24],[.83,.37],[.94,.26],[1,.28]],'#867985','#ffcb9d',0,.046)
  ridge([[0,.45],[.24,.25],[.35,.36],[.48,.29],[.57,.165],[.63,.23],[.71,.31],[.8,.43],[1,.32]],'#43556a','#d6a795',0,.04,true)
  ridge([[0,.38],[.25,.4],[.5,.52],[.66,.42],[.78,.485],[.94,.34],[1,.3]],'#465e70','#81929a',.014,.048)
  ridge([[0,.29],[.18,.35],[.37,.37],[.51,.43],[.71,.56],[.89,.51],[1,.43]],'#253f51','#4d6473',.025,.036)
  ridge([[0,.48],[.26,.46],[.63,.62],[.86,.54],[1,.49]],'#172c39','#23313d',.048,.027)
  if(menu){
    for(let i=0;i<52;i++){
      const x=rnd()**1.5*w*.485
      fir(g,x,.67*h,h*(.17+rnd()*.66)*(1-x/w*1.36),'#10212b',rnd)
    }
    for(let i=0;i<18;i++){
      let f=rnd()
      fir(g,w*(.90+f*.125),.622*h,h*(.15+f*f*.44)*(.55+.63*rnd()),'#12232c',rnd)
    }
  }
  return g.canvas
}
function grain(g,w,h,rnd,amount){
  const img=g.getImageData(0,0,w,h),data=img.data
  for(let i=0;i<data.length;i+=4){
    const shade=(rnd()-.5)*amount*(i/data.length>.65?2.8:1)
    for(let j=0;j<3;j++)data[i+j]+=shade
  }
  g.putImageData(img,0,0)
}
export function title(canvas,img){
  const w=canvas.width,h=canvas.height,g=canvas.getContext('2d'),small=w/h<1.03,rnd=random(34)
  g.drawImage(panorama(w,h,true),0,0)
  const level=h*(small?.65:.64),road=x=>level-x*.074
  const asphalt=gradient(g,h,[[.53,'#837368'],[.76,'#464447'],[1,'#242630']])
  poly(g,asphalt,0,level,w,road(w),w,h,0,h)
  for(let i=0;i<26;i++){
    const x=w*i/25,y=road(x)
    g.fillStyle='#1b2026';g.fillRect(x,y-.056*h,h*.009,h*.065)
    g.fillStyle='#ffa33d';g.fillRect(x,y-.052*h,h*.01,h*.012)
  }
  for(const [offset,depth,color] of [[-.035,.023,'#252d37'],[-.035,.003,'#eecda0'],[-.024,.003,'#8a8d95'],[-.017,.003,'#111922'],[.023,.007,'#beb3a0']]){
    poly(g,color,0,level+h*offset,w,road(w)+h*offset,w,road(w)+h*(offset+depth),0,level+h*(offset+depth))
  }
  for(let i=0;i<2;i++){
    const y=h*(.99+i*.055)
    poly(g,'#dd9437',0,y,w,h*(.69+i*.016),w,h*(.699+i*.016),0,y+h*.027)
  }
  grain(g,w,h,rnd,9)
  const size=small?Math.min(1.12*w,h*.85):Math.min(.626*w,h*1.08)
  const left=(small?.508:.714)*w-size/2,top=h*(small?.652:.593)-size*.25
  g.save()
  g.translate(left,top);g.scale(size/1480,size/1480)
  g.fillStyle='#0b0e17db';g.beginPath();g.ellipse(685,587,610,113,-.093,0,7);g.fill()
  g.drawImage(img,0,0);g.restore()
}

// Perspective road projection for environments without hardware acceleration.
export async function software(canvas,road) {
  const g=canvas.getContext('2d')
  const [rear,turn]=await Promise.all([picture('chase'),picture('corner')])
  let sky,forest=[]
  function resize(){
    if(!(innerWidth>0&&innerHeight>0))return
    const scale=Math.min(devicePixelRatio,1.5,1600/innerWidth)
    canvas.width=innerWidth*scale;canvas.height=innerHeight*scale
    if(sky)return
    sky=panorama(1800,810,false)
    forest=['#143632','#254537','#33513a','#112e2b'].map((color,i)=>{
      const layer=surface(200,500)
      fir(layer,100,495,490,color,random(i*1024))
      return layer.canvas
    })
  }
  resize()
  function render(run,view,brake){
    const W=canvas.width,H=canvas.height
    const p=road.point(run.s,run.d),yaw=p.yaw+run.heading*.38+road.curve(run.s)*3
    const cos=Math.cos(yaw),sin=Math.sin(yaw)
    const far=view==='far',bumper=view==='bumper'
    const eye=far?4.15:bumper?1.25:2.48,back=far?8.2:bumper?-1.35:6.3
    const zoom=Math.min(W*.82,H*.95),horizon=H*(bumper?.464:.365)
    g.drawImage(sky,400+Math.sin(yaw)*330,0,1066,810,0,0,W,H*.84)
    g.fillStyle=p.h>1440?'#827349':'#45643c';g.fillRect(0,horizon,W,H-horizon)
    function proj(s){
      const q=road.point(s),dx=q.x-p.x,dz=q.z-p.z
      const f=sin*dx-cos*dz,l=cos*dx+sin*dz
      const k=zoom/Math.max(.35,f+back)
      return {x:W/2+k*l,y:horizon+k*(eye+p.h+f*p.grade-q.h),k,f,q}
    }
    // Stop at the tangent of the first switchback. A later leg may be
    // behind the camera even while the immediate road remains in view.
    const near=Math.floor((run.s-back)/2)*2
    const visible=[]
    for(let s=near;s<run.s+230;s+=2){
      const cur=proj(s)
      if(visible.length&&cur.f<=visible.at(-1).cur.f)break
      visible.push({cur,s})
    }
    let last=null
    for(let i=visible.length-1;i>=0;i--){
      const {cur,s}=visible[i]
      const {x,y,k,q,f}=cur
      if(f+back<-2)break
      if(!last){last=cur;continue}
      const stripe=(l,r,c)=>poly(g,c,x+l*k,y+1,x+r*k,y+1,last.x+r*last.k,last.y-1,last.x+l*last.k,last.y-1)
      const high=q.h>1400
      if(last.y<y){
        stripe(-200,200,high?(s%4?'#827345':'#847748'):(s%4?'#56763d':'#537139'))
        stripe(-3.7,3.7,'#a29176')
        stripe(-q.w,q.w,s%4?'#52535a':'#55565b')
        for(const sign of [-1,1]){
          stripe(sign*.045,sign*.135,'#ffc149')
          stripe(sign*2.83,sign*2.93,'#e3e0d7')
          stripe(sign*1,sign*1.7,'#0001')
        }
      }
      const gate=gates.indexOf(s)
      if(gate!==-1){
        const span=k*(q.w+(gate===0||gate===gates.length-1?gateOffset:.39))
        for(const sign of [-1,1]){
          g.fillStyle='#18212c';g.fillRect(x+sign*span-k*.2,y-4*k,.4*k,4.1*k)
          g.fillStyle='#fc5822';g.fillRect(x+sign*span-k*.21,y-1.3*k,.42*k,1.31*k)
        }
        g.fillStyle='#141e2a';g.fillRect(x-span-.2*k,y-4.5*k,span*2+.4*k,k)
        g.fillStyle='#fff';g.font='italic 800 '+Math.max(1,k*.84)+'px Race';g.textAlign='center'
        g.fillText(gate===5?'FINISH':gate?'SPLIT 0'+gate:'START',x,y-3.74*k)
        for(let j=0;j<20;j++)stripe(-3+j*.3,-2.7+j*.3,j%2?'#fafafa':'#15202c')
      }
      for(const sign of [-1,1]){
        const rnd=random((s+1200)*3527+sign*11491)
        if(!high && s>24 && s%4===0){
          const size=(5+rnd()*7)*k,tx=x+(6+rnd()*4)*k*sign
          if(size<H*5)g.drawImage(forest[Math.floor(rnd()*4)],tx-size*.2,y-size,size*.4,size)
        }else if(s%6===0&&gate<0){
          const tx=x+(5+rnd()*2)*k*sign,r=(.35+rnd())*k
          poly(g,'#615f57',tx-r,y,tx-r*.7,y-r*.69,tx,y-r*.82,tx+r,y)
          poly(g,'#988e7c',tx-r,y,tx-r*.7,y-r*.69,tx,y-r*.82,tx-.3*r,y)
        }
        if(s%16===0 && gate<0){
          g.fillStyle='#473e31';g.fillRect(x+sign*3.55*k,y-k*.86,.14*k,.86*k)
          g.fillStyle='#ffad36';g.fillRect(x+sign*3.55*k,y-k*.81,.14*k,.16*k)
        }
      }
      last=cur
    }
    if(!bumper){
      const w=zoom*(far?.29:.417),h=w*430/580
      const steer=run.heading+.078*run.steer
      g.save();g.translate(W*.5,horizon+eye*zoom/back+.046*zoom)
      g.fillStyle='#09101ac4';g.beginPath();g.ellipse(0,-h*.12,w*.45,h*.105,0,0,7);g.fill()
      if(steer<0)g.scale(-1,1)
      g.drawImage(Math.abs(steer)>.036?turn:rear,-w/2,-h,w,h)
      if(brake){
        g.fillStyle='#ff22009c'
        for(const x of [-.19,.19])g.fillRect(w*(x-.065),-h*.399,w*.13,h*.044)
      }
      g.restore()
    }
  }
  return {resize,render}
}
