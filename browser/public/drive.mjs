import {modes,isMode,recoveryLimit,recoverySeconds} from './difficulty.mjs'
export const clamp=(v,a,b)=>Math.max(a,Math.min(v,b))
export const mix=(a,b,t)=>a+(b-a)*t
export const gates=[0,3020,6210,8090,10292,11908]
export const wallLength=12
export const wallInset=1.45 // clearance from asphalt to inside face, in metres
export const gateOffset=wallInset+.25
export const atWall=s=>Math.abs(s)<=wallLength||Math.abs(s-gates.at(-1))<=wallLength
const shoulderDepth=1.15 // metres beyond the asphalt, the whole car is off
const wallImpactSpeed=3 // outward speed in m/s at the narrower gate barriers
const stuckSeconds=1.5
export const names=['Toll House','Lower Forest','Signal Corps','Cragway Turn','Cow Pasture','Summit']
export const time=t=>[Math.floor(t/60),Math.floor(t%60),Math.floor(t*1000)%1000].map((n,i)=>String(n).padStart(i===2?3:2,'0')).join(':').replace(/:(\d{3})$/,'.$1')
export function makeRoad(points) {
  const at=i=>points[clamp(i,0,points.length-1)]
  let prev=0
  const rows=points.map(([x,h,z,w],i)=>{
    const a=at(i-2),b=at(i+2)
    let yaw=Math.atan2(b[0]-a[0],a[2]-b[2])
    yaw+=Math.round((prev-yaw)/(2*Math.PI))*2*Math.PI
    prev=yaw
    return {x,h,z,w,yaw,grade:(b[1]-a[1])/8}
  })
  function point(s,d=0) {
    const f=clamp(s/2+30,0,rows.length-1.001),i=Math.floor(f),t=f-i
    const a=rows[i],b=rows[i+1],yaw=mix(a.yaw,b.yaw,t)
    return {x:mix(a.x,b.x,t)+Math.cos(yaw)*d,h:mix(a.h,b.h,t),z:mix(a.z,b.z,t)+Math.sin(yaw)*d,
      w:mix(a.w,b.w,t),yaw,grade:mix(a.grade,b.grade,t)}
  }
  function curve(s){return (point(s+4).yaw-point(s-4).yaw)/8}
  // Warn about the tightest part within braking distance, looking past short kinks.
  function note(s,v) {
    let best=0, turn=null
    for(let m=6;m<Math.max(110,v*3.6)&&s+m<11908;m+=4){
      const k=curve(s+m),strength=Math.abs(k)/(1+m*.009)
      if(Math.abs(k)>.009 && strength>best) {
        best=strength
        turn={dir:k<0?'Left':'Right',dist:m,speed:Math.round(3.6*Math.sqrt(10/Math.abs(k))/5)*5}
      }
    }
    return turn
  }
  return {point,curve,note,rows}
}
// Ratios, crank torque samples (475 RPM spacing) and aero from CarLab.cpp and Midnight2026.h.
const gears=[3.12,2.28,1.77,1.44,1.21,1.06]
const torque=[120,160,210,270,330,425,555,710,840,905,922,907,832,771,715,668,624,581,534,484,430]
const rpmPerMS=4.44*60/(2*Math.PI*.325)
// Fraction of the required cornering force supplied without steering input.
// Fade more quickly above 94 km/h. Keep full steering authority for the driver.
export const steeringAssist=(v,level='easy')=>modes[level].assist*clamp(.54-v*.002-Math.max(0,v-26)*.009,.22,.54)

export class Run {
  constructor(road,start=0,level='easy') {
    if(!isMode(level))throw new RangeError('Unknown difficulty')
    this.level=level
    this.road=road
    this.start=start
    this.end=start?start+1:5
    this.s=gates[start]-12
    this.next=start
    this.splits=[]
    this.elapsed=this.penalty=this.recoveries=this.spin=0
    this.finished=this.dnf=false
    this.center()
  }
  center() {
    this.v=this.d=this.heading=this.steer=this.throttle=this.gear=this.shift=this.acc=this.lateral=0
    this.rpm=1500
    this.stuckTime=0
    this.off=this.contact=false
  }
  recover() {
    if(this.finished||this.dnf)return
    if(this.next>this.start){
      this.penalty+=recoverySeconds
      this.elapsed+=recoverySeconds
      if(++this.recoveries>recoveryLimit){
        this.dnf=true
        this.v=0
        return
      }
    }
    this.center()
  }
  step(dt,gas,brake,steering) {
    if(this.finished||this.dnf)return
    const {s,d,v,road}=this,p=road.point(s),k=road.curve(s)
    const gravel=clamp((Math.abs(d)+1-p.w)/1.3,0,1)
    this.throttle=mix(this.throttle,gas,1-Math.exp(-dt*14))
    this.steer=mix(this.steer,steering,1-Math.exp(-dt*(steering?9:13)))
    const wheel=v*rpmPerMS
    this.shift=Math.max(0,this.shift-dt)
    if(!this.shift){
      if(this.gear<5 && wheel*gears[this.gear]>8050){this.gear++;this.shift=.06}
      else if(this.gear && wheel*gears[this.gear]<5150 && wheel*gears[this.gear-1]<7750){this.gear--;this.shift=.06}
    }
    const ratio=gears[this.gear]
    this.rpm=clamp(Math.max(1500+this.throttle*2300,wheel*ratio),1500,9500)
    const ix=this.rpm/475,j=Math.min(19,Math.floor(ix))
    const rho=h=>1.225*(1-.0000225577*h)**4.25588
    const derate=.5+.5*rho(Math.max(1000,p.h))/rho(1000)
    const force=this.shift || this.rpm>=9500?0:mix(torque[j],torque[j+1],ix-j)*derate*ratio*4.44*.85/.325
    const q=.5*rho(p.h)*v*v, g=9.81
    const grip=(g+q*3.2/1120)*1.5*(1-.65*gravel)
    const demand=k*v*v
    const driver=this.steer*Math.min(16,1.4+v*.59,v*v*.24)
    const tune=modes[this.level]
    const recenter=tune.centering*clamp(d,-2,2)*Math.min(.16,v*.05)*(1-Math.abs(this.steer))
    const lat=clamp(steeringAssist(v,this.level)*demand+driver-recenter,-grip,grip)
    this.lateral=lat
    const traction=grip*Math.sqrt(Math.max(.18,1-(lat/grip)**2))
    const drive=brake?-Math.min(17,traction*1.25)*brake:Math.min(force*this.throttle/1120,traction)
    this.acc=drive-g*p.grade-q*1.06/1120-.28-(1-this.throttle)*.9-gravel*(1.2+v*.74)
    this.v=Math.max(0,v+dt*this.acc)
    this.spin+=dt*v/.325
    const damping=tune.alignment*(2.5+Math.min(2,v/15))
    this.heading=clamp(this.heading+dt*((lat-demand)/Math.max(4,v)-damping*this.heading),-.6,.6)
    const sideways=v*Math.sin(this.heading)
    this.d+=sideways*dt
    const wall=atWall(s)
    const edge=p.w+(wall?wallInset-1.1:shoulderDepth)
    this.off=Math.abs(this.d)>p.w
    if(this.next>this.start)this.elapsed+=dt
    // A shallow slide is drivable. Only a full departure, a hard impact
    // or a sustained off-road stall requires an automatic recovery.
    this.stuckTime=this.off&&this.v<1?this.stuckTime+dt:0
    if(this.stuckTime>=stuckSeconds||
       (Math.abs(this.d)>=edge&&(!wall||Math.sign(this.d)*sideways>=wallImpactSpeed))){
      this.recover()
      return
    }
    if(Math.abs(this.d)>edge){
      this.d=Math.sign(this.d)*edge
      this.heading=0
      if(!this.contact)this.v*=.27
      this.contact=true
    }else if(Math.abs(this.d)<edge-.2)this.contact=false
    // A barrier must not guide the car through a whole sector on the throttle.
    // Steering back onto the road or recovering releases a Hard-mode stop.
    if(this.level==='hard'&&this.contact&&Math.sign(this.d)*steering>=0){
      this.v=0
      return
    }
    this.s+=v*Math.cos(this.heading)*dt/Math.max(.68,1-k*this.d)
    if(this.s>=gates[this.next]){
      const overshoot=dt*(this.s-gates[this.next])/Math.max(1e-8,this.s-s)
      // The start and finish pillars sit behind the roadside barriers.
      if(this.next>0&&this.next<gates.length-1&&Math.abs(this.d)>p.w-.95){
        this.d=Math.sign(this.d)*(p.w-.95)
        this.heading=0
        this.v*=.45
      }
      if(this.next===this.start)this.elapsed=overshoot
      else this.splits.push(this.elapsed-overshoot)
      if(this.next===this.end){
        this.finished=true
        this.elapsed-=overshoot
        this.s=gates[this.end]
      }
      this.next++
    }
  }
}
