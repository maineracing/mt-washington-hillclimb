import * as T from './vendor/three.module.min.js'

// A sky and treeline reflection for the clear coat, independent of render resolution.
function reflections(){
  const faces=[]
  for(let i=0;i<6;i++){
    const c=document.createElement('canvas'); c.width=c.height=256
    const g=c.getContext('2d')
    if(i===2 || i===3){
      g.fillStyle=i===2?'#839bbb':'#312b29';g.fillRect(0,0,256,256)
    }else{
      const sky=g.createLinearGradient(0,0,0,256)
      for(const [p,col] of [[0,'#839bbb'],[.28,'#bad9ff'],[.41,'#fff3da'],[.48,'#ffb989'],[.5,'#181c29'],[.6,'#544845'],[1,'#312b29']])sky.addColorStop(p,col)
      g.fillStyle=sky;g.fillRect(0,0,256,256)
      g.fillStyle='#182538'
      for(let x=0;x<256;x++){
        const h=8+5*Math.cos(x*.026)+4*Math.sin(x*.13)+Math.sin(x*1.4)*3
        g.fillRect(x,128-h,1,h+1)
      }
    }
    faces.push(c)
  }
  const tex=new T.CubeTexture(faces)
  tex.colorSpace=T.SRGBColorSpace;tex.needsUpdate=true
  return tex
}

export function carModel(buffer) {
  const bytes=new Uint8Array(buffer), header=bytes.indexOf(10)
  const data=new DataView(buffer)
  let pos=header+1
  const envMap=reflections()
  const finishes={
    Paint_Body:[0x1b2432,.37], Midnight_Carbon:[0x10131a,.14],
    Midnight_AeroEdges:[0xe74b14,.09],Trim_SatinBlack:[0x151921,.09],
    Metal_Aluminum:[0xa2a4a7,.28],Metal_Steel:[0x484a55,.19],
    Glass_Smoked:[0x09111e,.32],Glass_Windscreen:[0x09111e,.32],
    Lamp_RedLens:[0xaa0010,.14,0xe5000c],Lamp_RedLED:[0xff2420,0,0xff281d],
    Lamp_StopSegments:[0xe80009,.05,0xff0803],Lamp_WhiteLED:[0xffffff,0,0xffedcc],
    Lamp_Amber:[0xff6310,.05],Lamp_ReverseBlade:[0xbfb8ad,.15],
    Midnight_OZ_Graphite:[0x816347,.23],Brake_Rotor:[0x383641,.07],Rubber_Tire:[0x191a1f,.013]
  }
  const lamps=[]
  const [body,wheel]=JSON.parse(new TextDecoder().decode(bytes.subarray(0,header))).map(({vertices,groups})=>{
    const xyz=new Float32Array(vertices*3), normals=new Float32Array(vertices*3)
    for(let v=0;v<vertices;v++,pos+=9){
      for(let a=0;a<3;a++){
        xyz[v*3+a]=data.getInt16(pos+a*2,true)*.0001
        normals[v*3+a]=data.getInt8(pos+6+a)/127
      }
    }
    const geo=new T.BufferGeometry(),mats=[]
    geo.setAttribute('position',new T.BufferAttribute(xyz,3))
    geo.setAttribute('normal',new T.BufferAttribute(normals,3))
    const indices=new Uint32Array(Object.values(groups).reduce((a,b)=>a+b))
    let offset=0
    for(const [key,count] of Object.entries(groups)){
      const [color,reflectivity,emissive=0]=finishes[key]||[0x10121a,.035]
      const mat=new T.MeshPhongMaterial({color,emissive,envMap,reflectivity,
        combine:T.AddOperation,side:T.DoubleSide,shininess:48,specular:key==='Rubber_Tire'?0x090909:0x53535a})
      if(key==='Lamp_ClearCover'){mat.transparent=true;mat.opacity=.2}
      if(key==='Lamp_RedLens'||key==='Lamp_StopSegments')lamps.push(mat)
      geo.addGroup(offset,count,mats.length)
      mats.push(mat)
      for(let i=0;i<count;i++,pos+=4)indices[offset++]=data.getUint32(pos,true)
    }
    geo.setIndex(new T.BufferAttribute(indices,1))
    const part=new T.Mesh(geo,mats)
    part.castShadow=part.receiveShadow=true
    return part
  })
  const car=new T.Group()
  car.add(body)
  const wheels=[]
  for(const x of [-.925,.925])for(const z of [-1.36,1.315]){
    const part=wheel.clone()
    part.position.set(x,.325,z)
    if(x>0)part.scale.x=-1
    wheels.push(part)
    car.add(part)
  }
  const shadow=document.createElement('canvas'); shadow.width=128;shadow.height=256
  const ctx=shadow.getContext('2d')
  ctx.filter='blur(9px)';ctx.fillStyle='#060310'
  ctx.fillRect(20,23,88,211)
  const shade=new T.Mesh(new T.PlaneGeometry(3.2,5.9),new T.MeshBasicMaterial({
    map:new T.CanvasTexture(shadow),transparent:true,opacity:.92,depthWrite:false}))
  shade.rotation.x=-Math.PI/2;shade.position.y=.027;car.add(shade)
  car.animate=(run,braking)=>{
    for(const wheel of wheels)wheel.rotation.set(-run.spin,wheel.position.z<0?-.28*run.steer:0,0,'YXZ')
    body.rotation.z=run.lateral*.0021
    body.rotation.x=run.v>0?run.acc*.0014:0
    for(const lamp of lamps)lamp.emissiveIntensity=braking?2:.55
  }
  return car
}
