import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import assert from 'node:assert/strict';
const src=readFileSync(process.argv[2],'utf8').split('<script>')[1].split('</script>')[0];
const nodes=new Map();
function element(){return {selectedIndex:0,children:[],style:{setProperty(k,v){this[k]=v}},setAttribute(k,v){this[k]=v},append(e){this.children.push(e)},replaceChildren(){this.children=[]}}}
function querySelector(s){if(!nodes.has(s))nodes.set(s,element());return nodes.get(s)}
runInNewContext(src,{document:{querySelector,createElement:element}});
const buttons=querySelector('nav').children, select=querySelector('header').children[0];
assert.equal(buttons.length,7);
for(let i=0;i<select.children.length;i++){
 select.selectedIndex=i;select.onchange();
 for(const b of buttons){
  b.onclick();
  assert(b['aria-pressed']);
  const lanes=querySelector('#chart').children;
  assert.equal(lanes.length,13);
  for(const row of lanes){
   assert.equal(row.children[1].children.length,3);
   for(const bar of row.children[1].children){
    assert(parseFloat(bar.style.width)>=0 && parseFloat(bar.style.width)<=100);
    assert(!bar.title.includes('NaN'));
   }
  }
 }
}
console.log('PASS seven views, 13 lanes and all trials');
