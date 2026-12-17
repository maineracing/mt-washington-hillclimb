// The selected log is the only source of car position, attitude and readouts.
const driveReplay=(()=>{
  'use strict';
  const panel=document.createElement('section');
  panel.className='panel';
  panel.style.cssText='margin:12px 0;padding:12px';
  panel.innerHTML=`
    <div class="row">
      <button id="showReplay" class="open" aria-expanded="false" aria-controls="replayBody">▶ Replay</button>
      <span class="sub" id="replayHint">Follow A’s recorded path, controls and wheel speeds. Select B for a second line.</span>
      <label class="open push">Open video<input id="replayFile" type="file" accept="video/*"></label>
    </div>
    <div id="replayBody" hidden>
      <div class="row" style="align-items:start;margin-top:12px">
        <div style="flex:1.3 1 510px;min-width:0">
          <canvas style="max-width:1120px;margin:auto" id="replayScene" width="1100" height="565" aria-label="Recorded trajectory, pedals, wheel speeds, ABS and eight-second history"></canvas>
          <div class="row" style="margin:10px 0">
            <button id="playReplay" class="open">Play</button>
            <button id="stepBack" aria-label="Previous sample">−1</button>
            <button id="stepNext" aria-label="Next sample">+1</button>
            <select id="replayRate" aria-label="Replay speed">
              <option value=".25">¼×</option><option value=".5">½×</option><option value="1" selected>1×</option><option value="1.5">1.5×</option>
            </select>
            <span id="replayTime" class="sub"></span>
            <select id="replayJump" aria-label="Replay event" style="max-width:240px"></select>
          </div>
          <label class="sub"><input id="nextLap" type="checkbox" checked> Continue to next lap without video</label>
          <input id="replaySeek" type="range" min="0" step="1" value="0" aria-label="Replay sample" style="width:100%;accent-color:var(--a)">
        </div>
        <div id="replayVideo" hidden style="flex:1 1 380px;min-width:0"></div>
      </div>
    </div>`;
  $('stats').before(panel);
  const scene=$('replayScene'),g=scene.getContext('2d'),slider=$('replaySeek'),jumpMenu=$('replayJump');
  const mint='#5be6c1',blue='#81baff',gold='#ffca70',red='#ff8973',white='#eff6ff',muted='#a9bfd3',grid='#273747';
  const paths=new WeakMap();
  function path(r){
    if(paths.has(r))return paths.get(r);
    const p=new Path2D(),c=r.c;
    let last=0;
    for(let i=0;i<r.n;i++){
      const x=c.x_m[i],y=c.y_m[i];
      if(!i||c.time[i]-c.time[i-1]>.25)p.moveTo(x,y);
      else if(i===r.n-1||Math.hypot(x-c.x_m[last],y-c.y_m[last])>.2)p.lineTo(x,y);
      else continue;
      last=i;
    }
    paths.set(r,p);return p;
  }
  function label(x,y,s,size=18,color=white,align='left'){
    g.fillStyle=color;g.font='600 '+size+'px system-ui';g.textAlign=align;g.textBaseline='middle';g.fillText(s,x,y);
  }
  function bar(x,y,w,v,color){
    g.fillStyle=grid;g.fillRect(x,y-5,w,10);
    if(finite(v)){g.fillStyle=color;g.fillRect(x,y-5,w*clamp(v,0,1),10)}
  }
  function road(c,i){
    const x=c.x_m[i],y=c.y_m[i],angle=c.yaw_deg[i]*Math.PI/180;
    g.save();g.beginPath();g.rect(14,57,652,280);g.clip();
    g.translate(310,204);g.scale(7,7);g.rotate(-angle);g.translate(-x,-y);
    g.strokeStyle=grid;g.lineWidth=.12;g.beginPath();
    for(let n=-6;n<=6;n++){
      const u=Math.floor(x/10)*10+n*10,v=Math.floor(y/10)*10+n*10;
      g.moveTo(u,y-60);g.lineTo(u,y+60);g.moveTo(x-60,v);g.lineTo(x+60,v);
    }
    g.stroke();
    const compare=B&&B.venue===A.venue;
    if(compare){g.strokeStyle=blue;g.lineWidth=.45;g.stroke(path(B))}
    g.strokeStyle='#3e756d';g.lineWidth=.5;g.stroke(path(A));
    g.beginPath();
    for(let j=lower(c.time,c.time[i]-8);j<=i;j++){
      if(j&&c.time[j]-c.time[j-1]>.25)g.moveTo(c.x_m[j],c.y_m[j]);
      else g.lineTo(c.x_m[j],c.y_m[j]);
    }
    g.strokeStyle=mint;g.lineWidth=.72;g.stroke();
    g.restore();
    g.fillStyle=white;g.fillRect(287,194,46,20);
    g.fillStyle='#20354b';g.fillRect(295,196,27,16);
    g.fillStyle=mint;g.fillRect(301,197,14,14);
    g.fillStyle=c.brake[i]>.05?red:muted;g.fillRect(284,195,4,18);
    g.fillStyle=muted;g.fillRect(30,320,70,2);label(65,303,'10 m',15,white,'center');
    label(24,363,'A   Recent path',17,mint);
    if(compare)label(199,363,'B   Comparison',17,blue);
    label(656,363,'Heading right   /   10 m grid',16,muted,'right');
  }
  function paint(i){
    if(i<0||!A||!visiblePanel())return;
    const c=A.c,t=c.time[i];
    slider.value=i;
    $('replayTime').textContent=t.toFixed(2)+' / '+c.time.at(-1).toFixed(2)+' s';
    g.fillStyle='#0b1420';g.fillRect(0,0,1100,565);
    g.fillStyle='#131f2c';g.fillRect(680,0,420,390);
    label(22,28,'TELEMETRY REPLAY',19,mint);
    label(655,28,'Session '+c.time_s[i].toFixed(2)+' s   ·   '+(finite(c.route_m?.[i])?'Course '+c.route_m[i].toFixed(1):'Run '+c.distance[i].toFixed(1))+' m',18,white,'right');
    road(c,i);
    label(704,31,'SPEED   /   km/h',17,muted);label(1078,31,'LONGITUDINAL',17,muted,'right');
    label(703,78,fmt(c.kmh[i],1),42);
    label(1078,78,fmt(c.long_g?.[i],2)+' g',32,c.long_g?.[i]<-.15?red:mint,'right');
    for(const [j,k,title,col] of [[0,'brake','Brake',red],[1,'throttle','Throttle',mint]]){
      const v=c[k][i],y=137+j*39;
      label(704,y,title);bar(815,y,177,v,col);label(1078,y,fmt(100*v,0)+'%',18,col,'right');
    }
    label(704,222,'WHEEL SPEED   /   km/h',17,muted);label(1078,222,'ABS',17,muted,'right');
    wheels.forEach((w,j)=>{
      const v=Math.abs(c[w+'_wheel_m_s']?.[i])*3.6,a=c[w+'_abs']?.[i],y=259+j*35;
      label(705,y,w);bar(758,y,155,v/Math.max(150,c.kmh[i]),blue);
      label(994,y,finite(v)?v.toFixed(1):'—',18,white,'right');
      label(1078,y,!finite(a)?'—':a?'ON':'off',17,a?gold:muted,'right');
    });
    const begin=clamp(t-4,0,Math.max(0,c.time.at(-1)-8)),px=z=>155+113*(z-begin);
    const start=lower(c.time,begin),end=lower(c.time,begin+8.001);
    let max=100;
    for(let j=start;j<end;j++)max=Math.max(max,c.kmh[j]);
    for(let j=0;j<=8;j++){g.fillStyle=grid;g.fillRect(px(begin+j),410,1,118)}
    for(const [k,name,col,y,cap] of [['kmh','Speed',mint,464,max],['brake','Brake',red,528,1]]){
      label(23,y-22,name,19,col);g.strokeStyle=col;g.lineWidth=3;g.beginPath();
      for(let j=start;j<end;j++){
        const x=px(c.time[j]),v=y-46*c[k][j]/cap;
        if(j===start||c.time[j]-c.time[j-1]>.25)g.moveTo(x,v);else g.lineTo(x,v);
      }
      g.stroke();
    }
    g.fillStyle=white;g.fillRect(px(t),406,2,126);
    label(155,547,begin.toFixed(1)+' s',15,muted);label(1059,547,(begin+8).toFixed(1)+' s',15,muted,'right');
    if(A.maxGap>.25)label(600,547,'Gaps in recording',15,gold,'center');
  }

  const play=$('playReplay'),rate=$('replayRate');
  let frame=0,media=null;
  function visiblePanel(){return !$('replayBody').hidden}
  function playing(){return !!frame || (media?.linked() && !media.video.paused)}
  function buttons(){play.textContent=playing()?'Pause':'Play'}
  function stop(){
    cancelAnimationFrame(frame);frame=0;buttons();
  }
  function pause(){
    stop();if(media?.linked())media.video.pause();
  }
  function show(on){
    $('replayBody').hidden=!on;
    $('showReplay').setAttribute('aria-expanded',String(on));
    $('showReplay').textContent=on?'Hide replay':'▶ Replay';
    if(!on){pause();media?.video.pause();return}
    if(unit!=='s'){
      const i=sample(A);$('axis').value='time';setAxis();
      if(i>=0)select(i);
    }
    if(!pinned||sample(A)<0)select(0);
    paint(sample(A));buttons();
  }
  function configure(){
    stop();
    if(!A)return;
    slider.max=A.n-1;
    jumpMenu.replaceChildren(new Option('Jump to event',''),...A.events.map(e=>
      new Option(e.label+' · '+A.c.time[e.i].toFixed(2)+' s',String(e.i))));
    $('replayHint').textContent=unit==='s'?'Recorded motion · A in mint, matching venue B in blue. Use Open video to add a Camtasia export.':
      'Playing switches the chart to elapsed time.';
    paint(sample(A));
  }
  function select(i){
    pinned=true;cursor=A.x[i];
    if(cursor<lo||cursor>hi)zoom(cursor-(hi-lo)*.2,cursor+(hi-lo)*.8);
    else cursorLayer();
  }
  function seek(i){
    pause();
    if(unit!=='s'){$('axis').value='time';setAxis()}
    select(clamp(i,0,A.n-1));
    window.dispatchEvent(new Event('drive-sample'));
  }
  function toggle(){
    if(playing()){pause();return}
    if(!A)return;
    const index=sample(A);
    if(!pinned||index<0||index===A.n-1)seek(0);
    else if(unit!=='s')seek(index);
    if(media?.linked()){
      media.play();
      return;
    }
    const start=A.c.time_s[sample(A)],clock=performance.now();
    function advance(now){
      const current=start+(now-clock)*.001*Number(rate.value);
      if(!finite(current)){stop();return}
      const crossed=current>A.c.time_s.at(-1);
      if(crossed){
        const next=runs.indexOf(A)+1,r=runs[next];
        if(!$('nextLap').checked||!r||r.session!==A.session||r.rev!==A.rev||r.lap!==A.lap+1||
           r.c.time_s[0]-A.c.time_s.at(-1)>.25||r.c.time_s[0]<=A.c.time_s.at(-1)){
          select(A.n-1);stop();return;
        }
        $('first').value=String(next);choose();
      }
      const i=nearest(A.c.time_s,current);
      if(!pinned||i!==sample(A))select(i);
      frame=requestAnimationFrame(advance);
      if(crossed)buttons();
    }
    frame=requestAnimationFrame(advance);buttons();
  }
  $('showReplay').onclick=()=>show(!visiblePanel());
  play.onclick=toggle;
  rate.onchange=()=>{
    const running=!!frame;stop();
    if(media)media.rate(Number(rate.value));
    if(running)toggle();
  };
  slider.oninput=()=>seek(+slider.value);
  $('stepBack').onclick=()=>seek(sample(A)-1);
  $('stepNext').onclick=()=>seek(sample(A)+1);
  jumpMenu.onchange=()=>{if(jumpMenu.value!=='')seek(+jumpMenu.value);jumpMenu.value=''};
  scene.onclick=e=>{
    const rect=scene.getBoundingClientRect();
    if((e.clientY-rect.top)/rect.height<.7)return;
    const start=clamp(A.c.time[Math.max(0,sample(A))]-4,0,Math.max(0,A.c.time.at(-1)-8));
    seek(nearest(A.c.time,start+clamp(((e.clientX-rect.left)*1100/rect.width-155)/113,0,8)));
  };
  plot.addEventListener('pointerdown',pause);
  plot.addEventListener('keydown',stop);
  xy.addEventListener('click',stop);
  window.addEventListener('drive-axis',configure);
  window.addEventListener('drive-sample',stop);
  window.addEventListener('drive-cursor',()=>{if(visiblePanel())paint(sample(A))});
  configure();
  return {show,stop,bind(controller){
    media=controller;
    media.video.addEventListener('play',stop);
    media.video.addEventListener('pause',buttons);
    media.video.addEventListener('ratechange',()=>{
      const option=[...rate.options].find(o=>+o.value===media.video.playbackRate);
      if(option)rate.value=option.value;
    });
  }};
})();
