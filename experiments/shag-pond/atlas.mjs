import {homedir as home} from 'node:os';
import {mkdirSync} from 'node:fs';
import {pathToFileURL} from 'node:url';
const workspace=pathToFileURL(home()+'/VehicleLabExperiments/local/');
mkdirSync(new URL('shag-review/',workspace),{recursive:true});
mkdirSync(new URL('forest-lab/',workspace),{recursive:true});
// Four procedural cutouts. Coordinates in a 512-square tile from the base up.
import {writeFileSync} from 'node:fs';
const n=1024, data=Buffer.alloc(18+n*n*4);
data[2]=2;data.writeUInt16LE(n,12);data.writeUInt16LE(n,14);data[16]=32;data[17]=8;
let seed=425785,tile=0;
const rand=()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296);
const sign=()=>rand()*2-1;
for(let i=18;i<data.length;i+=4)data.fill(95,i,i+3);
function blade(x,y,u,v,w,shade,oval=false){
 let len=Math.hypot(u,v),a=-v/len,b=u/len;
 for(let i=0;i<len;i+=.6){
  let t=i/len,r=w*(oval?Math.sin(t*Math.PI)**.68:1-.9*t);
  for(let j=-r;j<=r;j+=.7){
   let X=Math.round(x+t*u+j*a),Y=Math.round(y+t*v+j*b);
   if(Math.min(X,Y)<3||Math.max(X,Y)>508)continue;
   let k=18+4*(X+(tile%2)*512+n*(Y+(tile<2?512:0)));
   let light=Math.min(255,shade*(.73+.4*t+.11*sign()+(j>0?.13:0)+(Math.abs(j)<.7?.14:0)));
   data[k]=light*.85; data[k+1]=light;data[k+2]=light;data[k+3]=255;
  }
 }
}
for(let i=0;i<194;i++){
 let x=256+sign()*130,y=4,dx=sign()*150+(x-256)*.32,h=65+rand()**1.3*405,sh=85+rand()*146;
 for(let k=0;k<9;k++){
  let t=k/9,u=dx*(2*k+1)/81,v=h/9*(1.28-.68*t);
  blade(x,y,u,v,1+3.1*(1-t),sh*(.48+.6*t));x+=u;y+=v;
 }
}
tile=1;
for(let i=0;i<14;i++){
 let x=256+sign()*39,y=3,dx=sign()*195,h=140+rand()*343;
 for(let k=0;k<10;k++){
  let t=k/10,u=dx/10+sign()*12,v=h/10+sign()*8;
  blade(x,y,u,v,3,113);x+=u;y+=v;
  for(let d of [-1,1]){
   let U=d*(28+rand()*48),V=sign()*37+21;
   blade(x,y,U,V,1.6,102);
   for(let l=0;l<6;l++)blade(x+U*l/6,y+V*l/6,d*(10+rand()*34),sign()*28+7,6+rand()*8,(99+rand()*117)*(.6+.47*t),true);
  }
 }
}
tile=2;
for(let i=0;i<9;i++){
 let x=256+sign()*36,y=0,dx=sign()*197,h=200+rand()*262;
 for(let k=0;k<31;k++){
  let t=k/31,u=(.53+t)*dx/31,v=(1.65-1.38*t)*h/31;
  blade(x,y,u,v,2.5,146);x+=u;y+=v;
  if(k<5)continue;
  for(let d of [-1,1]){
   let s=23*Math.sin(Math.PI*t)**.65;
   blade(x,y,d*s+.9*u,.6*s+.3*v-d*u*.8,3.7,(115+i*10)*(.66+.51*t),true);
  }
 }
}
tile=3;
for(let i=0;i<40;i++){
 let x=255+sign()*50,y=25+rand()*270,dx=sign()*248,h=52+rand()*165;
 blade(256,4,x-256,y,5,82);blade(x,y,dx,h,3.5,98);
 for(let j=0;j<30;j++){
  let t=j/30,a=x+t*dx,b=y+t*h,u=sign()*60,v=rand()*56;
  blade(a,b,u,v,2.6,103);
  for(let k=0;k<14;k++)blade(a+u*k/14,b+v*k/14,sign()*19,sign()*16+6,1.6,70+rand()*138);
 }
}
writeFileSync(new URL('shag-review/Sprays.tga',workspace),data);
