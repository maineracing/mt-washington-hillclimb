// Original seamless, four-metre material fields for Mini Rally.
// Generate at the repository root before running build_rally_material.py.
import {mkdirSync,writeFileSync} from 'node:fs'
import {resolve} from 'node:path'
import {fileURLToPath} from 'node:url'
const dest=fileURLToPath(new URL('../unreal/CarSim/Saved/RallyGravel/',import.meta.url))
mkdirSync(dest,{recursive:true})
const N=2048, count=N*N
let seed=48721
function random(){
  seed=(Math.imul(1664525,seed)+1013904223)>>>0
  return seed/4294967296
}
const sat=v=>Math.max(0,Math.min(1,v))
const byte=v=>Math.round(255*sat(v))
const index=(x,y)=>(y&(N-1))*N+(x&(N-1))
const mix=(a,b,t)=>a+(b-a)*t
const curve=t=>t*t*(3-2*t)
const field=()=>new Float32Array(count)
const soil=field(), macro=field(), height=field(), mineral=field(), chips=field()

// Periodic value noise for sub-centimetre dirt and larger soil variations.
function octave(dst,size,amp){
  const w=N/size, grid=Float32Array.from({length:w*w},()=>random()-.5)
  const at=(x,y)=>grid[(y&(w-1))*w+(x&(w-1))]
  for(let y=0;y<N;y++){
    const j=Math.floor(y/size), b=curve(y/size-j)
    for(let x=0;x<N;x++){
      const i=Math.floor(x/size), a=curve(x/size-i)
      dst[y*N+x]+=amp*mix(mix(at(i,j),at(i+1,j),a),mix(at(i,j+1),at(i+1,j+1),a),b)
    }
  }
}
for(const [s,a] of [[512,.47],[256,.38],[128,.24],[64,.15],[32,.09]])octave(macro,s,a)
for(const [s,a] of [[64,.21],[16,.23],[8,.24],[4,.30],[2,.33],[1,.47]])octave(soil,s,a)

// Randomly oriented, chipped facets. Store coverage separately so the
// material can reveal fine soil when tires sweep the larger stones away.
for(const [number,lo,hi] of [[130000,1.1,3.8],[29000,3.8,7],[8900,7,12],[1750,12,19],[240,19,28]]){
  for(let k=0;k<number;k++){
    const x=random()*N,y=random()*N,r=mix(lo,hi,random()**1.6)
    const a=random()*Math.PI,c=Math.cos(a)/r,s=Math.sin(a)/r
    const stretch=1.04+random()*1.24,tilt=random()*.48-.24
    const shade=.19+.70*random(), type=.25+.75*random(), ridge=.3+random()*.25
    const span=Math.ceil(r*1.18)
    for(let j=Math.floor(y)-span;j<=y+span;j++)for(let i=Math.floor(x)-span;i<=x+span;i++){
      const u=(i-x)*c+(j-y)*s,v=((j-y)*c-(i-x)*s)*stretch, p=index(i,j)
      const d=Math.max(Math.abs(u),Math.abs(.48*u+.94*v),Math.abs(.64*u-.88*v),
        .79*Math.abs(v)-tilt*u)+.22*soil[p]
      if(d>=1.08)continue
      const depth=r*ridge*sat(1.22-d*1.26)*(.85+tilt*u)
      if(depth<height[p])continue
      const edge=sat((1.02-d)*r*.74)
      height[p]=depth
      mineral[p]=sat(shade*(.52+.48*edge)+.1*u+soil[p]*.19)
      chips[p]=type*sat((1.07-d)*r*1.25)
    }
  }
}
function tga(channels){
  const buf=Buffer.alloc(18+count*channels)
  buf[2]=2
  buf.writeUInt16LE(N,12)
  buf.writeUInt16LE(N,14)
  buf[16]=8*channels
  buf[17]=32+(channels===4?8:0)
  return buf
}
const masks=tga(4), normal=tga(3)
for(let p=0;p<count;p++)height[p]+=.74*soil[p]
for(let y=0;y<N;y++)for(let x=0;x<N;x++){
  const p=y*N+x, i=18+p*4, j=18+p*3
  const dx=(height[index(x-1,y)]-height[index(x+1,y)])*.73
  const dy=(height[index(x,y-1)]-height[index(x,y+1)])*.73
  const inv=.5/Math.sqrt(1+dx*dx+dy*dy)
  normal[j]=byte(.5+inv)
  normal[j+1]=byte(.5+dy*inv)
  normal[j+2]=byte(.5+dx*inv)
  masks[i]=byte(chips[p])
  masks[i+1]=byte(.50+soil[p]+.18*macro[p])
  masks[i+2]=byte(chips[p]>.01?mineral[p]:.46)
  masks[i+3]=byte(.5+1.28*macro[p])
}
writeFileSync(resolve(dest,'T_RallyAggregate.tga'),masks)
writeFileSync(resolve(dest,'T_RallySlope.tga'),normal)
console.log('Wrote procedural Mini Rally material fields to',dest)
