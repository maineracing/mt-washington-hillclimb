import {readFile,writeFile} from 'node:fs/promises';
import {buildRallyProps} from './rally.mjs';

const target=new URL('../unreal/CarSim/Content/Data/rally-props.json',import.meta.url);
const geometry=buildRallyProps();
// Keep each face on its own line so changes stay local in source control.
const entries=Object.entries(geometry).map(([id,model])=>{
  const collision=model.collision ? '"collision": '+JSON.stringify(model.collision)+', ' : '';
  return '  '+JSON.stringify(id)+': {'+collision+'"faces": [\n'+
    model.faces.map(face=>'    '+JSON.stringify(face)).join(',\n')+'\n  ]}';
});
const text='{\n'+entries.join(',\n')+'\n}\n';
if (process.argv.includes('--check')) {
  if (text!==await readFile(target,'utf8')) throw Error('Run node shared-assets/build.mjs to refresh the rally geometry.');
} else await writeFile(target,text);
console.log(entries.length+' rally props · '+text.length+' bytes');
