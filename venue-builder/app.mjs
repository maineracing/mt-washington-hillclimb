import {measuredRoutes, checkObjects, addHill, exportManifest, exportDocuments, withPlacements} from './model.mjs';

import {renderProp} from './preview.mjs';

const $ = id => document.getElementById(id);
function el(tag, cls, text='') {
  const node = document.createElement(tag);
  node.className = cls;
  node.textContent = text;
  return node;
}
let manifest, models, assets, route, asset, selected, span, notice;
const history = [];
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
  history.push({manifest:structuredClone(manifest), key:$('route').value});
  if (history.length > 40) history.shift();
  $('undo').disabled = false;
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
function draw() {
  const strip = $('strip'), start = startM(), end = start+span;
  $('distance').textContent = Math.round(start)+' – '+Math.round(end)+' m';
  $('pan').disabled = $('zoomOut').disabled = span===route.length_m;
  $('zoomIn').disabled = span<=20;
  strip.replaceChildren(el('span','edge','RIGHT  +'));
  for (let i=0;i<=5;i++) {
    const tick=el('span','tick',Math.round(start+i*span/5)+'');
    tick.style.left=i*20+'%';
    strip.append(tick);
  }
  const proposed=draft();
  const range=Math.max(12,Math.abs(proposed.offset_m)||0,...objects().map(o=>Math.abs(o.offset_m)));
  function marker(obj,i) {
    if (!(obj.station_m>=start && obj.station_m<=end && Number.isFinite(obj.offset_m))) return;
    const item=lookup(obj.asset);
    const node=el(i<0?'span':'button', i<0?'marker draft':'marker');
    node.append(icon(item));
    node.style.left=(obj.station_m-start)*100/span+'%';
    node.style.top=(50+Math.max(-1,Math.min(1,obj.offset_m/range))*36)+'%';
    node.title=item.name+' · '+obj.station_m+' m · '+obj.offset_m+' m';
    node.setAttribute('aria-label',node.title);
    if (i>=0) node.onclick=event=>{event.stopPropagation();edit(i);};
    strip.append(node);
  }
  objects().forEach((obj,i)=>{if(i!==selected) marker(obj,i);});
  marker(proposed,-1);
  strip.onclick=event=>{
    const rect=strip.getBoundingClientRect();
    $('station').value= Math.min(route.length_m,Math.max(0,Math.round((start+span*(event.clientX-rect.left)/rect.width)*10)/10));
    $('offset').value=Math.max(-100,Math.min(100,Math.round(((event.clientY-rect.top)/rect.height-.5)*range/.36*10)/10));
    draw();
  };
}
function commit(next) {
  try { checkObjects(route,next,assets); } catch(error) {message(error.message);return;}
  snapshot();
  route.objects=next;
  edit(-1);
}
let previewRequest=0;
async function updatePreview() {
  const request=++previewRequest;
  const yaw=$('yaw').valueAsNumber || 0;
  if (asset.type==='rally') $('preview').src=renderProp(asset,models[asset.id],yaw,true);
  if (asset.type!=='rallykit') return;
  const item=asset;
  try {
    if(!models[item.id]) {
      $('preview').src='/rallykit/'+item.thumbnail+'.png';
      const response=await fetch('/rallykit/'+item.hash+'.rkm');
      if(!response.ok) throw Error();
      models[item.id]=new DataView(await response.arrayBuffer());
    }
    if(request===previewRequest) $('preview').src=renderProp(item,models[item.id],yaw,true);
  } catch {
    if(request===previewRequest) message('Unable to preview '+item.name+'. Check the RallyKit import.');
  }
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
$('edit').oninput=draw;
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
$('undo').onclick=()=>{
  const prev=history.pop();
  manifest=prev.manifest;
  openRoute(prev.key);
  $('undo').disabled=!history.length;
};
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
    setTimeout(()=>URL.revokeObjectURL(link.href),1000);
    message(kit?'Exported RallyKit placements for all routes.':
      docs.kit.routes.length?'Exported base venues. Export placements.json for RallyKit objects too.':'Exported saved base venues.');
  } catch(error) { message(error.message); }
};
try {
  const load=async path=>(await fetch(path)).json();
  const catalog=await load('/shared-assets.json');
  manifest=await load('/venues.json');
  exportManifest(manifest,catalog.assets);
  const kit=await load('/rallykit.json').catch(()=>({assets:[],warning:'RallyKit unavailable.'}));
  assets=[...catalog.assets,...kit.assets];
  if(kit.assets.length) {
    for(const id of ['kitGuide','collection','kitExport']) $(id).hidden=false;
    for(const name of new Set(kit.assets.map(item=>item.collection)))
      $('collection').add(new Option('RallyKit · '+name,name));
    if(kit.placements) {
      try { manifest=withPlacements(manifest,assets,kit.placements); }
      catch { kit.warning='Unable to load placements.json. Check the routes and asset IDs before replacing it.'; }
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
  $('export').disabled=false;
  $('message').textContent='';
  document.querySelector('main').hidden=false;
} catch (error) {
  $('message').textContent='Unable to load the builder. '+error.message;
}
