import {homedir as home} from 'node:os';
import {mkdirSync} from 'node:fs';
import {pathToFileURL} from 'node:url';
const workspace=pathToFileURL(home()+'/VehicleLabExperiments/local/');
mkdirSync(new URL('shag-review/',workspace),{recursive:true});
mkdirSync(new URL('forest-lab/',workspace),{recursive:true});
// Bake approximate sky access and direct occlusion from the installed stage canopy.
// Texture spans 1536 m at 37.5 cm per texel. RGB channels store projected shade,
// overhead cover and tree-base occlusion. The sun is pitch -40, yaw -115 in UE.
import {readFileSync,writeFileSync} from 'node:fs';
import {homedir} from 'node:os';
import {join} from 'node:path';
const stage=readFileSync(join(homedir(),'MaineRacing/Stages/nefr-2021-shag-pond.mrstage'));
const [meta,v,f,trees,rows]=[8,12,16,20,24].map(i=>stage.readUInt32LE(i));
const offset=36+meta+12*(v+f);
if(stage.toString('ascii',0,4)!=='MRS1'||offset+16*trees+204*rows!==stage.length)throw Error('Unexpected MRS1 input');
const n=4096,sc=n/1536,pixels=Buffer.alloc(18+3*n*n);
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
for(let i=0;i<trees;i++){
 let [x,y,z,h]=[0,4,8,12].map(j=>stage.readFloatLE(offset+16*i+j));
 y=-y;
 const r=Math.min(4.6,h*(.13+R()*.11));
 occlude(x,y,1.4*r,.94,1);occlude(x,y,.69*r,.96,2);
 for(let l=0;l<14;l++){
   const t=R()*6.2832,d=R()*r*.92,dz=z-320+h*(.38+.59*R());
   occlude(x+d*Math.cos(t)-dz*.50366,y+d*Math.sin(t)-dz*1.08011,r*(.34+.57*R()),.70+.28*R(),0);
 }
}
writeFileSync(new URL('shag-review/Cover.tga',workspace),pixels);
