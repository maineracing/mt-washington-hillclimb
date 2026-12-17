import {homedir as home} from 'node:os';
import {mkdirSync,readFileSync,writeFileSync} from 'node:fs';
import {pathToFileURL} from 'node:url';
const workspace=pathToFileURL(home()+'/VehicleLabExperiments/local/');
mkdirSync(new URL('forest-lab/',workspace),{recursive:true});
// Same fixed sun projection as Shag Pond. The loop uses the simulator's actual instances.
const base=new URL('forest-lab/',workspace);
for(const loop of process.argv.includes('--loop')?[true]:[false,true]){
 const list=loop?readFileSync(new URL('forest.csv',base),'utf8').trim().split(/\r?\n/).map(r=>r.split(',').map(Number)):null;
 let stage,trees,offset;
 if(!loop){
   stage=readFileSync(home()+'/MaineRacing/Stages/nefr-2021-morton-cutoff.mrstage');
   if(stage.length<36||stage.toString('ascii',0,4)!=='MRS1')throw Error('Unexpected MRS1 header');
   const [meta,v,f,count,rows]=[8,12,16,20,24].map(i=>stage.readUInt32LE(i));
   trees=count;
   offset=36+meta+12*(v+f);
   if(offset+16*trees+204*rows!==stage.length)throw Error('Unexpected MRS1 input');
 }
const n=loop?2048:4096,sc=n/(loop?768:4864),pixels=Buffer.alloc(18+3*n*n);
pixels[2]=2;pixels.writeUInt16LE(n,12);pixels.writeUInt16LE(n,14);pixels[16]=24;pixels[17]=32;
let seed=51021;
const R=()=>((seed=(Math.imul(1664525,seed)+1013904223)>>>0)/4294967296);
function occlude(x,y,r,strength,c){
 x=x*sc+n/2;y=y*sc+n/2;r*=sc;
 for(let j=Math.max(0,Math.floor(y-r));j<Math.min(n,y+r);j++)for(let i=Math.max(0,Math.floor(x-r));i<Math.min(n,x+r);i++){
  const a=Math.max(0,1-((i-x)**2+(j-y)**2)/(r*r));
  const k=18+3*(j*n+i)+2-c;
  pixels[k]+=(255-pixels[k])*a*strength;
 }
}
for(let i=0;i<(loop?list.length:trees);i++){
 let [x,y,z,h]=loop?list[i]:[0,4,8,12].map(j=>stage.readFloatLE(offset+16*i+j));
 if(!loop)y=-y;
 const r=Math.min(4.6,h*(.13+R()*.11));
 occlude(x,y,1.4*r,.94,1);occlude(x,y,.69*r,.96,2);
 for(let l=0;l<14;l++){
   const t=R()*6.2832,d=R()*r*.92,dz=z-(loop?0:485)+h*(.38+.59*R());
   occlude(x+d*Math.cos(t)-dz*.50366,y+d*Math.sin(t)-dz*1.08011,r*(.34+.57*R()),.70+.28*R(),0);
 }
}
const tag=loop?'Loop':'Morton';
writeFileSync(new URL(tag+'.tga',base),pixels);
console.log(tag,loop?list.length:trees);
}
