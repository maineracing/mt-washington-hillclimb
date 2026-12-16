import {stripPosition, measuredRoutes, checkObjects, addHill, exportManifest, exportDocuments, withPlacements} from './model.mjs';

import {drawPreview,renderProp} from './preview.mjs';

const $ = id => document.getElementById(id);
function el(tag, cls, text='') {
  const node = document.createElement(tag);
  node.className = cls;
  node.textContent = text;
  return node;
}
let manifest, models, assets, route, asset, selected, span, notice;
const history = [], future = [];
let exported;
const state = () => ({manifest:structuredClone(manifest),key:$('route').value});
function fingerprints() {
  const {base,kit}=exportDocuments(manifest,assets);
  return {base:JSON.stringify(base),kit:JSON.stringify(kit)};
}
function syncChanges() {
  const current=fingerprints();
  const pending=[];
  if (current.base!==exported.base) pending.push('venues.json');
  if (current.kit!==exported.kit) pending.push('placements.json');
  $('pending').textContent=pending.length ? 'Unexported · '+pending.join(' + ') : '';
  $('undo').disabled=!history.length;
  $('redo').disabled=!future.length;
  if (pending.length) window.addEventListener('beforeunload',warn);
  else window.removeEventListener('beforeunload',warn);
}
function warn(event) {
  event.preventDefault();
  event.returnValue=true;
}
const objects = () => route.objects ?? [];
const lookup = id => assets.find(item => item.id === id);
function message(text) {
  clearTimeout(notice);
  $('message').textContent = text;
  notice = setTimeout(() => $('message').textContent = '', 4500);
}
function icon(item) {
  if (item.type==='rallykit') {
    const img=el('img','icon prop');
    img.src='/rallykit/'+item.thumbnail+'.png';
    img.alt='';
    return img;
  }
  if (item.type==='rally') {
    const img=el('img','icon prop');
    img.src=renderProp(item,models[item.id]);
    img.alt='';
    return img;
  }
  const node = el('span','icon');
  const shape = item.type === 'cone' ?
    '<path fill="#293834" d="M1 26 6 22h20l5 4-2 3H3Z"/><path fill="#'+item.color+'" d="M6 25 14 3h4l8 22Z"/><path fill="#fff9e8" d="M9 17h14l1 3H8Zm3-8h8l1 3H11Z"/>' :
    item.id.startsWith('tree.') ? '<path stroke="#865334" stroke-width="4" d="M16 20v10"/><path fill="#399776" d="M16 1 4 24h24Z"/><path fill="#76c894" d="M16 1 6 15h20Z"/>' :
    item.id.startsWith('grass.') ? '<path fill="#80b24e" d="M5 7 15 20 17 3 20 20 29 9 22 27H11Z"/>' :
    item.id==='road.edge-post' ? '<path fill="#d4ddd8" stroke="#627870" d="M12 29V3h8v26Z"/><path fill="#e87838" d="M12 7h8v6h-8Z"/>' :
    '<path fill="#93a09d" d="M2 22 7 10 18 6 29 14 30 24 21 27 6 26Z"/><path fill="#617773" d="M18 6 29 14 30 24 21 27 14 18Z"/>';
  node.innerHTML='<svg viewBox="0 0 32 32" aria-hidden="true">'+shape+'</svg>';
  return node;
}
function snapshot() {
  history.push(state());
  future.length=0;
  if (history.length > 40) history.shift();
}
function restore(from,to) {
  if (!from.length) return;
  to.push(state());
  const prev=from.pop();
  manifest=prev.manifest;
  openRoute(prev.key);
  syncChanges();
}
function openRoute(key) {
  const routes = measuredRoutes(manifest);
  $('route').replaceChildren(...routes.map(r => new Option(r.name,r.key)));
  const chosen = routes.find(r=>r.key===key) || routes[0];
  $('route').value = chosen.key;
  route = chosen.route;
  $('meta').textContent = [route.topology, route.length_m+' m', route.surfaces.join(' + ')].join('   ·   ');
  $('station').max = route.length_m;
  span = route.length_m;
  $('pan').value = 0;
  edit(-1);
}
const fields = {station:'station_m',offset:'offset_m',height:'height_m',yaw:'yaw_deg'};
function draft() {
  const obj = {asset:asset.id};
  for (const [id,key] of Object.entries(fields)) {
    const n = $(id).valueAsNumber;
    if (id==='station' || id==='offset' || n!==0) obj[key] = n;
  }
  return obj;
}
function edit(index, item) {
  $('editError').textContent='';
  selected = index;
  const current = objects()[index];
  asset = item || lookup(current?.asset) || asset || assets[0];
  $('active').replaceChildren(icon(asset),asset.name);
  $('details').hidden=!['rally','rallykit'].includes(asset.type);
  if (asset.type==='rallykit') {
    $('behavior').className='';
    $('behavior').textContent='RallyKit · Visual only';
    $('hint').textContent=asset.collection+' · '+asset.hint;
  }
  if (asset.type==='rally') {
    const solid=!!models[asset.id].collision;
    $('behavior').textContent=solid?'Solid barrier':'Visual only';
    $('behavior').className=solid?'solid':'';
    $('hint').textContent=asset.hint;
  }
  $('mode').textContent = current ? 'Edit placement' : 'New placement';
  $('save').textContent = current ? 'Save changes' : 'Add object';
  $('editing').hidden = !current;
  $('yaw').disabled = asset.type === 'cone';
  const start = startM();
  const position = current || {station_m:Math.round((start+span*.5)*10)/10,offset_m:asset.offset ?? 4.2};
  for (const [id,key] of Object.entries(fields)) $(id).value = position[key] ?? 0;
  updatePreview();
  if (current && (current.station_m < start || current.station_m > start+span)) center(current.station_m);
  for (const button of $('library').children)
    button.setAttribute('aria-pressed',button.dataset.id===asset.id);
  draw();
  renderList();
}
function renderList() {
  $('count').textContent = objects().length;
  const rows = objects().map((obj,i) => {
    const item = lookup(obj.asset);
    const button = el('button','row');
    const title = el('span','title');
    title.append(icon(item),item.name);
    button.append(title,el('span','',obj.station_m+' m'),el('span','',(obj.offset_m>0?'+':'')+obj.offset_m+' m'));
    button.setAttribute('aria-pressed',selected===i);
    button.onclick = () => edit(i);
    return {button, station:obj.station_m};
  });
  rows.sort((a,b)=>a.station-b.station);
  $('list').replaceChildren(...rows.map(row=>row.button));
}
function startM() { return (route.length_m-span)*$('pan').value/1000; }
function center(m) {
  $('pan').value = span===route.length_m ? 0 : (m-span/2)*1000/(route.length_m-span);
}
function zoom(factor) {
  const focus = $('station').valueAsNumber;
  span = Math.min(route.length_m, Math.max(20,span*factor));
  center(Number.isFinite(focus) ? focus : 0);
  draw();
}
let drag=null,suppressClick=false;
$('strip').addEventListener('pointerdown',()=>{if(!drag)suppressClick=false;},true);
$('strip').addEventListener('click',event=>{
  if(suppressClick && event.detail>0){
    event.stopImmediatePropagation();
    event.preventDefault();
    suppressClick=false;
  }
},true);
function cancelDrag(consumeClick=true) {
  if(!drag)return;
  const {node,id,left,top}=drag;
  suppressClick=consumeClick;
  drag=null;
  node.style.left=left;
  node.style.top=top;
  node.classList.remove('dragging');
  $('position').textContent='';
  if(node.hasPointerCapture(id))node.releasePointerCapture(id);
}
window.addEventListener('blur',()=>cancelDrag());

function draw() {
  cancelDrag();
  const strip = $('strip'), start = startM(), end = start+span;
  $('distance').textContent = Math.round(start)+' – '+Math.round(end)+' m';
  $('pan').disabled = $('zoomOut').disabled = span===route.length_m;
  $('zoomIn').disabled = span<=20;
  strip.replaceChildren(el('span','edge left','LEFT  −'),el('span','edge','RIGHT  +'));
  for (let i=0;i<=5;i++) {
    const tick=el('span','tick',Math.round(start+i*span/5)+'');
    tick.style.left=i*20+'%';
    strip.append(tick);
  }
  const proposed=draft();
  const range=Math.max(12,Math.abs(proposed.offset_m)||0,...objects().map(o=>Math.abs(o.offset_m)));
  const step=event=>event.shiftKey ? .1 : Number($('snap').value);
  function place(node,obj) {
    node.style.left=(obj.station_m-start)*100/span+'%';
    node.style.top=(50+Math.max(-1,Math.min(1,obj.offset_m/range))*36)+'%';
  }
  function positionDraft(pos) {
    $('station').value=pos.station_m;
    $('offset').value=pos.offset_m;
    $('editError').textContent='';
    draw();
  }
  function marker(obj,i) {
    if (!(obj.station_m>=start && obj.station_m<=end && Number.isFinite(obj.offset_m))) return;
    const item=lookup(obj.asset);
    const node=el(i<0?'span':'button', i<0?'marker draft':'marker');
    node.append(icon(item));
    place(node,obj);
    node.title=item.name+' · '+obj.station_m+' m · '+obj.offset_m+' m';
    node.setAttribute('aria-label',node.title);
    node.onclick=event=>{event.stopPropagation();if(i>=0)edit(i);};
    node.ondragstart=()=>false;
    node.onpointerdown=event=>{
      if(event.button!==0 || !event.isPrimary || drag)return;
      const rect=strip.getBoundingClientRect();
      if(!rect.width||!rect.height)return;
      event.preventDefault(); // Suppress the browser's native image drag.
      node.setPointerCapture(event.pointerId);
      drag={node,id:event.pointerId,x:event.clientX,y:event.clientY,rect,
        left:node.style.left,top:node.style.top,moved:false};
    };
    const owns=event=>drag?.node===node && drag.id===event.pointerId;
    function move(event) {
      if(!owns(event))return;
      const dx=event.clientX-drag.x,dy=event.clientY-drag.y;
      if(!drag.moved && Math.hypot(dx,dy)<4)return;
      drag.moved=true;
      // Retain the original grab point instead of jumping to the pointer.
      const x=(obj.station_m-start)/span+dx/drag.rect.width;
      const y=.5+obj.offset_m*.36/range+dy/drag.rect.height;
      const pos=stripPosition(x,y,start,span,range,route.length_m,step(event));
      place(node,pos);
      node.classList.add('dragging');
      $('position').textContent=pos.station_m+' m · offset '+pos.offset_m+' m';
      return pos;
    }
    node.onpointermove=move;
    node.onpointercancel=node.onlostpointercapture=event=>{if(owns(event))cancelDrag();};
    node.onpointerup=event=>{
      if(!owns(event))return;
      const pos=move(event);
      // A pointer release may dispatch a click on the parent after redraw.
      cancelDrag(Boolean(pos));
      if(!pos)return;
      if(pos.station_m===obj.station_m && pos.offset_m===obj.offset_m)return;
      if(i<0){positionDraft(pos);return;}
      const next=objects().slice();
      next[i]={...obj,...pos};
      commit(next,true);
    };
    strip.append(node);
  }
  objects().forEach((obj,i)=>{if(i!==selected) marker(obj,i);});
  marker(proposed,-1);
  strip.onclick=event=>{
    if(suppressClick || drag)return;
    const rect=strip.getBoundingClientRect();
    if(!rect.width||!rect.height)return;
    positionDraft(stripPosition((event.clientX-rect.left)/rect.width,(event.clientY-rect.top)/rect.height,
      start,span,range,route.length_m,step(event)));
  };
}
function commit(next,keepDraft=false) {
  try { checkObjects(route,next,assets); } catch(error) {$('editError').textContent=error.message;return;}
  snapshot();
  if(next.length) route.objects=next;
  else delete route.objects;
  syncChanges();
  if(keepDraft) {
    // A drag of another object must not discard unsaved form fields.
    $('editError').textContent='';
    draw();
    renderList();
  } else edit(-1);
}
const pendingModels=new Map();
function loadModel(item) {
  if(!pendingModels.has(item.id)) {
    const request=fetch('/rallykit/'+item.hash+'.rkm').then(async response=>{
      if(!response.ok) throw Error();
      return new DataView(await response.arrayBuffer());
    }).finally(()=>pendingModels.delete(item.id));
    pendingModels.set(item.id,request);
  }
  return pendingModels.get(item.id);
}

let previewRequest=0,previewFrame=null;
function updatePreview() {
  const request=++previewRequest;
  if(previewFrame!==null)cancelAnimationFrame(previewFrame);
  previewFrame=requestAnimationFrame(async ()=>{
    previewFrame=null;
    const canvas=$('previewCanvas'),image=$('preview'),item=asset;
    if(item.type!=='rally' && item.type!=='rallykit')return;
    image.hidden=true;
    const yaw=$('yaw').valueAsNumber || 0;
    try {
      if(item.type==='rallykit' && !models[item.id]) {
        canvas.hidden=true;
        const thumbnail='/rallykit/'+item.thumbnail+'.png';
        if(image.getAttribute('src')!==thumbnail)image.src=thumbnail;
        image.hidden=false;
        models[item.id]=await loadModel(item);
      }
      if(request!==previewRequest)return;
      drawPreview(canvas,item,models[item.id],yaw);
      image.hidden=true;
      canvas.hidden=false;
    } catch {
      if(request===previewRequest) {
        canvas.hidden=true;
        message('Unable to preview '+item.name+'. Check the model and reselect it.');
      }
    }
  });
}
function filterAssets() {
  const query=$('search').value.toLowerCase().trim();
  let count=0;
  for (const option of $('library').children) {
    const item=lookup(option.dataset.id);
    const library=$('collection').value;
    option.hidden=(library==='base' && item.type==='rallykit') ||
      (library==='kit' && item.type!=='rallykit') ||
      (library && !['base','kit'].includes(library) && item.collection!==library) ||
      ($('group').value && $('group').value!==(item.group || 'Base assets')) ||
      !(item.name+' '+item.id).toLowerCase().includes(query);
    if (!option.hidden) count++;
  }
  $('library').scrollTop=0;
  $('available').textContent=count;
  $('empty').hidden=count!==0;
}
$('search').oninput=filterAssets;
$('group').onchange=filterAssets;
$('collection').onchange=()=>{ $('group').value=''; filterAssets(); };
$('edit').oninput=()=>{ $('editError').textContent='';draw(); };
$('edit').addEventListener('invalid',event=>{
  $('editError').textContent=event.target.validationMessage;
},true);
$('duplicate').onclick=()=>{
  const original=objects()[selected];
  if(!original)return;
  const station_m=Math.round((original.station_m+10)*1e9)/1e9;
  commit([...objects(),{...original,station_m}]);
};
$('yaw').oninput=updatePreview;
$('edit').onsubmit=event=>{
  event.preventDefault();
  const next=objects().slice();
  next[selected<0 ? next.length : selected]=draft();
  commit(next);
};
$('cancel').onclick=()=>edit(-1);
$('remove').onclick=()=>commit(objects().filter((_,i)=>i!==selected));
$('route').onchange=()=>openRoute($('route').value);
$('zoomIn').onclick=()=>zoom(.5);
$('zoomOut').onclick=()=>zoom(2);
$('pan').oninput=draw;
$('undo').onclick=()=>restore(history,future);
$('redo').onclick=()=>restore(future,history);
document.addEventListener('keydown',event=>{
  if(!route || $('hill').open || event.isComposing || event.altKey || event.defaultPrevented)return;
  if(drag){
    if(event.key==='Escape'){event.preventDefault();cancelDrag();}
    return;
  }
  if(event.target.isContentEditable || event.target.closest?.('input,textarea,select'))return;
  const key=event.key.toLowerCase();
  if(event.ctrlKey || event.metaKey){
    if(key!=='z' && key!=='y')return;
    event.preventDefault();
    $(key==='y'||event.shiftKey?'redo':'undo').click();
  }else if(key==='escape'){
    edit(-1);
  }else if(key==='delete' && selected>=0 && !event.repeat){
    event.preventDefault();
    $('remove').click();
  }
});
$('new').onclick=()=>{$('hillError').textContent=''; $('hill').showModal();};
$('close').onclick=()=>$('hill').close();
$('hillForm').onsubmit=event=>{
  event.preventDefault();
  const next=structuredClone(manifest);
  try {
    const key=addHill(next,Object.fromEntries(new FormData(event.target)));
    snapshot();
    manifest=next;
    openRoute(key);
    syncChanges();
    $('hill').close();
    event.target.reset();
  } catch(error) { $('hillError').textContent=error.message; }
};
$('export').onclick=()=>download(false);
$('kitExport').onclick=()=>download(true);
function download(kit) {
  try {
    const docs=exportDocuments(manifest,assets);
    const data=JSON.stringify(kit?docs.kit:docs.base,null,2)+'\n';
    const link=el('a','');
    link.href=URL.createObjectURL(new Blob([data],{type:'application/json'}));
    link.download=kit?'placements.json':'venues.json';
    link.click();
    exported[kit?'kit':'base']=JSON.stringify(kit?docs.kit:docs.base);
    syncChanges();
    setTimeout(()=>URL.revokeObjectURL(link.href),1000);
    message(kit?'Exported RallyKit placements for all routes.':
      docs.kit.routes.length?'Exported base venues. Export placements.json for RallyKit objects too.':'Exported saved base venues.');
  } catch(error) { message(error.message); }
};
try {
  async function load(path) {
    const response=await fetch(path);
    if(!response.ok) throw Error('Cannot load '+path+' (HTTP '+response.status+').');
    try { return await response.json(); }
    catch { throw Error('Invalid JSON in '+path+'.'); }
  }
  const catalog=await load('/shared-assets.json');
  manifest=await load('/venues.json');
  exportManifest(manifest,catalog.assets);
  const kit=await load('/rallykit.json').catch(error=>({assets:[],warning:'RallyKit unavailable. '+error.message}));
  assets=[...catalog.assets,...kit.assets];
  if(kit.assets.length) {
    for(const id of ['kitGuide','collection','kitExport']) $(id).hidden=false;
    for(const name of new Set(kit.assets.map(item=>item.collection)))
      $('collection').add(new Option('RallyKit · '+name,name));
    if(kit.placements) {
      try { manifest=withPlacements(manifest,assets,kit.placements); }
      catch(error) { kit.warning='Unable to load placements.json. '+error.message; }
    }
  }
  if(kit.warning) {
    $('kitStatus').hidden=false;
    $('kitStatus').textContent=kit.warning;
  }
  models=await load('/rally-props.json');
  const groups=[...new Set(assets.map(item=>item.group || 'Base assets'))];
  for (const name of groups) $('group').add(new Option(name,name));
  if (catalog.schema_version!==1 || manifest.schema_version!==1) throw Error('Unsupported schema version.');
  exportManifest(manifest,assets);
  $('available').textContent=assets.length;
  for (const item of [...assets].sort((a,b)=>Number(b.type==='rally')-Number(a.type==='rally'))) {
    if (item.type==='rally' && !models[item.id]) throw Error('Missing model for '+item.id);
    if (item.type==='cone' && !/^[0-9a-f]{6}$/i.test(item.color)) throw Error('Invalid cone color.');
    const option=el('button','asset');
    option.append(icon(item),item.name);
    if(item.type==='rallykit') {
      const label=el('span','asset-label',item.name);
      label.append(el('span','source','RallyKit'));
      option.replaceChildren(icon(item),label);
    }
    option.dataset.id=item.id;
    option.title=item.id+' · '+(item.hint || item.mesh || 'Movable physics cone');
    option.onclick=()=>edit(-1,item);
    $('library').append(option);
  }
  filterAssets();
  asset=lookup('rally.chevron-left');
  openRoute('maineracing.mini-rally/forest');
  exported=fingerprints();
  syncChanges();
  $('export').disabled=false;
  $('message').textContent='';
  document.querySelector('main').hidden=false;
} catch (error) {
  $('message').textContent='Unable to load the builder. '+error.message;
}
