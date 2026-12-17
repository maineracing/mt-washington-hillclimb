import * as T from './vendor/three.module.min.js'
import {gates,clamp,mix,atWall,gateOffset,wallLength,wallInset} from './drive.mjs'
import {carModel} from './car.mjs'
const vec=(x,y,z)=>new T.Vector3(x,y,z)
let seed=401
const rand=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296)
function texture(w,h,draw){
  const c=document.createElement('canvas')
  c.width=w;c.height=h
  draw(c.getContext('2d'),w,h)
  const t=new T.CanvasTexture(c)
  t.colorSpace=T.SRGBColorSpace
  t.wrapS=t.wrapT=T.RepeatWrapping;t.anisotropy=4
  return t
}
function mesh(pos,colors,indices,mat,uv){
  const geo=new T.BufferGeometry()
  geo.setAttribute('position',new T.Float32BufferAttribute(pos,3))
  if(colors)geo.setAttribute('color',new T.Float32BufferAttribute(colors,3))
  if(uv)geo.setAttribute('uv',new T.Float32BufferAttribute(uv,2))
  if(indices)geo.setIndex(indices)
  geo.computeVertexNormals()
  return new T.Mesh(geo,mat)
}
function atmosphere(scene){
  const sky=new T.Mesh(new T.SphereGeometry(11000,32,24),new T.ShaderMaterial({
    side:T.BackSide,depthWrite:false,
    vertexShader:`varying vec3 dir;
      void main(){dir=position;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader:`varying vec3 dir;
    float hash(vec2 p){
      vec3 q=fract(p.xyx*vec3(.1031,.103,.0973));
      q+=dot(q,q.yzx+33.33);return fract((q.x+q.y)*q.z);
    }
    float noise(vec2 p){
      vec2 i=floor(p),f=fract(p); f=f*f*(3.-2.*f);
      return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y);
    }
    void main(){
      vec3 d=normalize(dir);
      float h=max(0.,d.y),s=distance(d,normalize(vec3(.91,.155,.385)));
      vec3 horizon=mix(vec3(.85,.83,.78),vec3(1.,.73,.49),exp(-s*1.5));
      vec3 col=mix(horizon,vec3(.17,.46,.69),1.-exp(-h*3.6));
      vec2 uv=d.xz/(h+.045)*vec2(2.,4.);
      float clouds=.5*noise(uv)+.26*noise(uv*2.1)+.15*noise(uv*4.4)+.09*noise(uv*9.);
      col=mix(col,mix(vec3(1.,.91,.83),vec3(.68,.69,.75),clouds),smoothstep(.49,.72,clouds)*.78*smoothstep(.0,.12,h));
      col+=vec3(1.,.55,.18)*.45*exp(-4.*s)+vec3(1.,.83,.56)*.6*exp(-17.*s);
      col+=vec3(1.,.97,.75)*(1.-smoothstep(.029,.032,s));
      gl_FragColor=vec4(col,1.);
    }`
  }))
  scene.add(sky)
  scene.fog=new T.FogExp2(0xb2c2cf,.00033)
  const sun=new T.DirectionalLight(0xffdda8,2.35)
  sun.castShadow=true
  sun.shadow.mapSize.set(1536,1536)
  Object.assign(sun.shadow.camera,{near:1,far:140,left:-30,right:30,top:30,bottom:-30})
  sun.shadow.normalBias=.025;sun.shadow.bias=-.0003
  scene.add(new T.HemisphereLight(0xcce3ff,0x93867f,1.65),sun,sun.target)
  return (cam,car)=>{
    sky.position.copy(cam.position)
    sun.target.position.copy(car.position)
    sun.position.set(56,39,26).add(car.position)
  }
}
function terrain(scene,heights){
  const mat=new T.MeshLambertMaterial({vertexColors:true,flatShading:true})
  const color=new T.Color()
  // Tile the height field for frustum culling. Keep the distant ridges coarse.
  for(let r=0;r<704;r+=64)for(let c=0;c<896;c+=64){
    const pos=[],colors=[],idx=[]
    const step=2,n=64/step+1
    for(let j=0;j<=64;j+=step)for(let i=0;i<=64;i+=step){
      let h=heights[(r+j)*897+c+i]/10
      pos.push((c+i)*16-6144,h,(r+j)*16-6144)
      color.set(h>1550?0x817866:h>1350?0x747346:h>1050?0x3d5645:0x244c42)
      color.multiplyScalar(.72+rand()*.55)
      colors.push(color.r,color.g,color.b)
      const a=(j/step)*n+i/step
      if(i&&j)idx.push(a-n-1,a-1,a,a,a-n,a-n-1)
    }
    scene.add(mesh(pos,colors,idx,mat))
  }
}
function asphalt(){
  return texture(512,1024,(g,w,h)=>{
    const img=g.createImageData(w,h)
    for(let x=0;x<w;x++)for(let y=0;y<h;y++){
      const i=4*(x+w*y),lane=Math.abs((x-w/2)/w)
      const track=7*Math.cos(lane*26)+3*Math.cos(lane*68)
      const v=80+track+(rand()-.5)*35+rand()*rand()*24
      const stripe=Math.abs(lane-.023)<.009,edge=lane>.462&&lane<.477
      let t=stripe||edge?.64+rand()*.25:0
      if(rand()<.08)t*=rand()
      img.data[i]=mix(v,v+166,t);img.data[i+1]=mix(v+1,v+(stripe?86:160),t)
      img.data[i+2]=mix(v+5,v+(stripe?-55:140),t);img.data[i+3]=255
    }
    g.putImageData(img,0,0)
    g.strokeStyle='#12151a4d'
    for(let j=0;j<14;j++){
      g.beginPath()
      let x=rand()*512,y=rand()*1024
      g.moveTo(x,y)
      for(let i=0;i<35;i++){x+=rand()*6-1.5;y+=rand()*8-4;g.lineTo(x,y)}
      g.stroke()
    }
  })
}
function pine(){
  // Irregular, overlapping branch whorls with lighter sunlit tips.
  const p=[],colors=[]
  const add=(a,b,c,col)=>{p.push(...a,...b,...c);colors.push(...col,...col,...col)}
  for(let j=0;j<8;j++){
    const ring=[],h=.12+j*.105,r=(1-j*.094)*.19
    for(let i=0;i<10;i++){
      const a=i*.62832+j,rad=(i%2?.78:1.18)*r
      ring.push([Math.sin(a)*rad,h+(i%2?.06:0)+rand()*.025,Math.cos(a)*rad])
    }
    for(let i=0;i<10;i++){
      const t=.45+rand()*.42+j*.055
      add(ring[i],ring[(i+1)%10],[0,h+.29-j*.02,0],[.034*t,.104*t,.053*t])
    }
  }
  for(let i=0;i<5;i++){
    const a=i*1.25664,b=a+1.25664
    add([Math.sin(a)*.014,-.1,Math.cos(a)*.014],[Math.sin(b)*.014,-.1,Math.cos(b)*.014],[0,.62,0],[.093,.055,.029])
  }
  const tree=mesh(p,colors,null,new T.MeshLambertMaterial({vertexColors:true,side:T.DoubleSide}))
  return tree
}
function batch(group,source,list,shadow=true,receive=true){
  if(!list.length)return
  const inst=new T.InstancedMesh(source.geometry,source.material,list.length)
  const dummy=new T.Object3D()
  list.forEach(([x,y,z,w,h,l,angle,tint,tilt=0],i)=>{
    dummy.position.set(x,y,z);dummy.rotation.set(tilt,angle,0,'YXZ')
    dummy.scale.set(w,h,l);dummy.updateMatrix()
    inst.setMatrixAt(i,dummy.matrix)
    if(tint)inst.setColorAt(i,new T.Color(tint))
  })
  inst.castShadow=shadow;inst.receiveShadow=receive;group.add(inst)
}
function course(scene,road) {
  // Anchor the verge to the displayed terrain, including the diagonal of its triangle.
  const heights=scene.userData.heights
  function surface(x,z){
    const u=(x+6144)/32,v=(z+6144)/32,i=Math.floor(u),j=Math.floor(v)
    const f=u-i,t=v-j,k=2*(j*897+i)
    const left=heights[k],right=heights[k+1796]
    const mid=t>f?heights[k+1794]:heights[k+2]
    return .1*((1-Math.max(f,t))*left+Math.min(f,t)*right+Math.abs(f-t)*mid)
  }
  const tar=new T.MeshLambertMaterial({map:asphalt(),side:T.DoubleSide})
  const dirt=new T.MeshLambertMaterial({side:T.DoubleSide,vertexColors:true,flatShading:true})
  const box=new T.Mesh(new T.BoxGeometry(),new T.MeshLambertMaterial())
  const rock=new T.Mesh(new T.DodecahedronGeometry(.5,0),new T.MeshLambertMaterial({flatShading:true}))
  const tree=pine(),chunks=[]
  const grass=mesh([-.2,0,0,-.4,1,0,.02,0,0, 0,0,-.17,.18,.85,.14,0,0,.14,
    0,0,.14,.48,.7,-.29,.24,0,-.1],null,null,new T.MeshLambertMaterial({side:T.DoubleSide}))
  for(let start=-60;start<11964;start+=120){
    const group=new T.Group()
    const pos=[],uv=[],idx=[],verge=[],cols=[],faces=[],trees=[],rocks=[],posts=[],tufts=[]
    const end=Math.min(start+120,11964)
    for(let s=start;s<=end;s+=2){
      const p=road.point(s),i=(s-start)/2*3
      for(const d of [-p.w,0,p.w]){
        const a=road.point(s,d)
        pos.push(a.x,a.h-Math.abs(d)*.015,a.z)
        uv.push(.5+.5*d/p.w,s/12)
      }
      if(i)idx.push(i-3,i,i-2,i-2,i,i+1,i-2,i+1,i-1,i-1,i+1,i+2)
      for(const sign of [-1,1]){
        const high=p.h>1380,alpine=p.h>1550
        const bank=Math.sin(s*.008)*sign
        const ground=alpine?0x8a804d:high?0x879143:0x6c8633
        const base=verge.length/3

        for(const [j,[d,y,tint]] of [[p.w-.01,-.05,0xa58d71],[p.w+.65,-.09,0xa8977c],
          [5,-.14,ground],[7,-.24+bank*.72+rand()*.23,ground],[11,-.9+bank*2+rand()*.3,ground],[15,-17,ground]].entries()){
          const a=road.point(s,d*sign),col=new T.Color(tint).multiplyScalar(.64+rand()*.52)
          const level=j===5?surface(a.x,a.z)-.65:a.h+y
          verge.push(a.x,level,a.z);cols.push(col.r,col.g,col.b)
          const b=base+j
          if(i&&j)faces.push(b-13,b-12,b-1,b-1,b-12,b)
          if(i&&j===3&&(s>18||s<-18)&&s<11890){
            if(p.h<1490&&rand()<(high?.16:.66)){
              const size=(high?2.1:4.2)+rand()*(high?3:8)
              trees.push([a.x,a.h+y-.28,a.z,size,size,size,rand()*6,rand()>.5?0xbbe5d2:0xfff0b9])
            }
            if(!alpine&&rand()<.76){
              const b=road.point(s,sign*(9+rand()*4)),size=(high?4:8)+rand()*9
              trees.push([b.x,b.h-2.5,b.z,size,size,size,rand()*6,0xbecfcd])
            }
          }
          if(i&&j===2){
            for(let n=0;n<6;n++){
              const a=road.point(s-rand()*2,sign*(3.81+rand()*1.82)),r=.14+rand()*.36
              tufts.push([a.x,a.h-.2,a.z,r,r,r,rand()*6,high?0xad9349:rand()>.5?0x628038:0xa0a444])
            }
          }
          if(i&&j===2&&rand()<(high?.86:.33)){
            const size=.22+rand()**3*(high?1.75:1.08)
            const rockData=[a.x,a.h-.09,a.z,size*1.5,size*.85,size*1.2,rand()*6,rand()>.5?0x857f75:0x6b6863]
            if(!atWall(s))rocks.push(rockData)
          }
          if(i&&j===1&&s%16===0&&!atWall(s)&&gates.every(g=>Math.abs(s-g)>5)){
            posts.push([a.x,a.h+.32,a.z,.13,.9,.13,-p.yaw,0x70503b],
              [a.x,a.h+.665,a.z,.135,.13,.14,-p.yaw,0xffbc37])
          }

        }
      }
    }
    const ribbon=mesh(pos,null,idx,tar,uv),edge=mesh(verge,cols,faces,dirt)
    ribbon.receiveShadow=edge.receiveShadow=true
    group.add(ribbon,edge)
    batch(group,grass,tufts,false);batch(group,tree,trees);batch(group,rock,rocks);batch(group,box,posts)
    group.visible=false;scene.add(group);chunks.push({start,group})
  }
  return s=>{for(const c of chunks)c.group.visible=c.start<s+520 && c.start>s-275}
}
// Use the same two-metre cross sections as the road mesh. Adjacent
// barrier blocks share their end face even on the steep summit bend.
export function barrierSections(road,gate,side){
  const sections=[]
  for(let s=gate-wallLength;s<=gate+wallLength;s+=2){
    const d=road.point(s).w+wallInset
    const a=road.point(s,side*d),b=road.point(s,side*(d+.5))
    sections.push([a.x,a.h-.22,a.z, b.x,b.h-.22,b.z,
      b.x,b.h+.56,b.z, a.x,a.h+.56,a.z])
  }
  return sections
}
function barriers(scene,road,gate){
  const materials=[0xf0e9df,0xf34e12].map(color=>
    new T.MeshLambertMaterial({color,flatShading:true,side:T.DoubleSide}))
  const batches=materials.map(()=>({positions:[],indices:[]}))
  for(const side of [-1,1]){
    const sections=barrierSections(road,gate,side)
    for(let i=1;i<sections.length;i++){
      const indices=[]
      for(let j=0;j<4;j++){
        const k=(j+1)%4
        indices.push(j,k,k+4,j,k+4,j+4)
      }
      if(i===1)indices.push(0,2,1,0,3,2)
      if(i===sections.length-1)indices.push(4,5,6,4,6,7)
      const batch=batches[i%2],base=batch.positions.length/3
      batch.positions.push(...sections[i-1],...sections[i])
      batch.indices.push(...indices.map(index=>base+index))
    }
  }
  batches.forEach(({positions,indices},i)=>{
    if(!indices.length)return
    const block=mesh(positions,null,indices,materials[i])
    block.castShadow=block.receiveShadow=true
    scene.add(block)
  })
}
function timing(scene,road){
  // Keep each gate independently culled, including its original shadow geometry.
  const box={geometry:new T.BoxGeometry(),material:new T.MeshLambertMaterial()}
  for(const [n,s] of gates.entries()){
    const p=road.point(s),gate=new T.Group(),big=n===0||n===5
    const blocks=[]
    const block=(x,y,z,w,h,d,color)=>blocks.push([x,y,z,w,h,d,0,color])
    gate.position.set(p.x,p.h,p.z)
    gate.rotation.set(Math.atan(p.grade),-p.yaw,0,'YXZ')
    const w=p.w+(big?gateOffset:.39)
    for(const sign of [-1,1]){
      const x=sign*w
      block(x,1.95,0,.46,4.6,.48,0x141d28)
      block(x,.57,0,.49,1.25,.5,0xff530e)
      for(let i=0;i<3;i++)block(x,3+i*.21,0,.48,.105,.5,0xff530e)
    }
    const map=texture(1024,128,(g,w,h)=>{
      g.fillStyle='#141922';g.fillRect(0,0,w,h)
      g.fillStyle='#ff5e21';g.fillRect(0,120,w,8)
      g.fillStyle='white';g.textAlign='center';g.font='italic 900 88px Arial'
      g.fillText(big?(n?'FINISH':'START'):'SPLIT  0'+n,512,94)
      for(const x of [8,836])for(let i=0;i<6;i++)for(let j=0;j<4;j++)if((i+j)%2===0)g.fillRect(x+i*30,j*30,30,30)
    })
    const sign=new T.Mesh(new T.PlaneGeometry(w*2+.48,.94),new T.MeshBasicMaterial({map,side:T.DoubleSide}))
    sign.position.y=4.18;gate.add(sign)
    for(let j=0;j<2;j++)for(let i=0;i<24;i++)
      block(p.w*((i+.5)/12-1),.016, .24*j,p.w/12,.01,.245,(i+j)%2?0xffffff:0x1e2530)
    batch(gate,box,blocks,true,false)
    if(big)barriers(scene,road,s)
    scene.add(gate)
  }
}

export function world(canvas,road,carData,mapData){
  const renderer=new T.WebGLRenderer({canvas,antialias:true,alpha:false,powerPreference:'high-performance'})
  const scene=new T.Scene()
  function dispose(){
    const resources=new Set()
    scene.traverse(obj=>{
      if(obj.isInstancedMesh)resources.add(obj)
      if(obj.geometry)resources.add(obj.geometry)
      if(obj.shadow)resources.add(obj.shadow)
      for(const material of [obj.material].flat())if(material){
        resources.add(material)
        for(const value of Object.values(material))if(value?.isTexture)resources.add(value)
      }
    })
    for(const resource of resources)resource.dispose?.()
    renderer.dispose()
  }
  try{
    renderer.shadowMap.enabled=true
    renderer.shadowMap.type=T.PCFShadowMap
    const cam=new T.PerspectiveCamera(55,1,.12,14000)
    const light=atmosphere(scene)
    scene.userData.heights=new Uint16Array(mapData)
    terrain(scene,scene.userData.heights)
    const select=course(scene,road)
    timing(scene,road)
    const car=carModel(carData),ahead=vec();scene.add(car)
    function resize(){
      if(!(innerWidth>0&&innerHeight>0))return
      cam.aspect=innerWidth/innerHeight
      renderer.setPixelRatio(Math.min(devicePixelRatio,1.75,Math.sqrt(2450000/(innerWidth*innerHeight))))
      renderer.setSize(innerWidth,innerHeight,false)
    }
    resize()
    function render(run,view,brake){
      const {s,d}=run
      select(s)
      const p=road.point(s,d),a=p.yaw
      ahead.set(Math.sin(a),p.grade,-Math.cos(a))
      car.position.set(p.x,p.h-.015*Math.abs(d)+.014,p.z)
      car.rotation.set(Math.atan(p.grade),-a-run.heading,0,'YXZ')
      car.visible=view!=='bumper'
      car.animate(run,brake)
      const hood=view==='bumper',far=view==='far'
      const portrait=clamp(1/cam.aspect-1,0,1.5)
      cam.fov=(hood?69:far?64:59)+run.v*.09+portrait*18
      const offset=hood?1.85:far?-9.3:-7.05
      const height=hood?1.12:far?4.2:2.67
      cam.position.copy(car.position).addScaledVector(ahead,offset)
      cam.position.y+=height
      const look=road.point(s+12+run.v*.15,d*.5)
      const turn=Math.atan2(look.x-p.x,p.z-look.z)-a
      // Clamp the preview angle at hairpins so the car stays in the frame.
      const peek=clamp(Math.atan2(Math.sin(turn),Math.cos(turn))*(hood?.68:.5),-.17,.17)
      cam.rotation.set(Math.atan(p.grade)-(hood?.038:far?.22:.147),
        -a-peek-run.heading*.28,0,'YXZ')
      cam.updateProjectionMatrix()
      light(cam,car)
      renderer.render(scene,cam)
    }
    return {render,resize,dispose}
  }catch(error){
    dispose()
    throw error
  }
}
