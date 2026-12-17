// Private notebook and local reports. Clips never pass through the HTTP server.
function driveTiming(run, marked=false) {
  // physics_step is empty at 20 Hz. Solver dt_s is not a game frame.
  if (!run || run.pro || !run.c.physics_step || !run.c.dt_s) return null;
  const ms = [];
  let first=0, last=run.n-1;
  if (marked) {
    const marks=run.events.filter(e=>e.type==='mark');
    if (marks.length<2) return null;
    first=marks[0].i;
    last=marks[1].i;
  }
  for (let i=first+1; i<=last; ++i) {
    const dt = run.c.dt_s[i];
    if (!Number.isFinite(run.c.physics_step[i]) || !Number.isFinite(run.c.physics_step[i-1]) ||
        !Number.isFinite(dt) || dt<=0) return null;
    ms.push(dt*1000);
  }
  if (ms.length<100) return null;
  ms.sort((a,b)=>a-b);
  const total = ms.reduce((a,b)=>a+b,0);
  return {seconds:total/1000, hz:1000*ms.length/total, p99:ms[Math.ceil(ms.length*.99)-1],
          worst:ms.at(-1), hitches:ms.filter(t=>t>1000/30).length};
}

function driveComparison(a,b) {
  const loss = 100*(1-a.hz/b.hz);
  const tail = 100*(a.p99/b.p99-1);
  return {loss,tail,warn:loss>=5 || tail>=10};
}

function driveIndex(times,videoTime,offset,scale=1) {
  const t = (videoTime-offset)/scale;
  if (t<times[0]-.00001 || t>times.at(-1)+.00001) return -1;
  return nearest(times,Math.max(times[0],Math.min(t,times.at(-1))));
}

(function driveReview(){
  'use strict';
  const panel=document.createElement('section');
  panel.className='panel';
  panel.style.cssText='padding:14px;margin:12px 0';
  panel.innerHTML=`
    <div class="row">
      <strong class="a">Drive video</strong>
      <select id="quality" aria-label="Capture quality">
        <option value="720">720p · 30 fps</option>
        <option value="1080">1080p · 30 fps</option>
        <option value="60">1080p · 60 fps</option>
      </select>
      <label><input type="checkbox" id="sound"> Request shared audio</label>
      <button id="destination">Choose output…</button>
      <button disabled id="recordDrive">Start recording</button>
      <button disabled id="stopDrive">Stop &amp; save</button>
      <label class="open push">Open video<input id="clipFile" type="file" accept="video/*"></label>
    </div>
    <div id="captureState" class="sub" role="status" style="margin-top:8px"></div>
    <details id="timing"><summary>Check for lag · A with video / B without</summary>
      <p class="sub">Compare matched, uninterrupted Pro driver runs on the same course. Game clock only, excluding the first interval. This does not measure display or input latency.</p>
      <label><input id="markedTiming" type="checkbox"> Only between the first two Page Up markers in each run</label>
      <div id="intervals"></div>
    </details>`;
  $('library').after(panel);
  const player=document.createElement('section');
  player.className='panel';
  player.style.cssText='padding:12px;grid-column:1/-1';
  player.hidden=true;
  player.innerHTML=`
    <div class="row"><strong class="a" id="clipName" style="overflow-wrap:anywhere"></strong>
      <button class="push" id="closeClip">Close video</button></div>
    <video id="driveMovie" controls playsinline preload="metadata" style="width:100%;max-height:36vh;background:#060b10;margin:8px 0"></video>
    <div class="row">
      <button id="backClip">−0.1 s</button><button id="forwardClip">+0.1 s</button>
      <button id="fineBack" aria-label="Back 17 milliseconds">−17 ms</button>
      <button id="fineNext" aria-label="Forward 17 milliseconds">+17 ms</button>
      <select id="clipRate" aria-label="Playback speed"><option>0.25</option><option>0.5</option><option selected>1</option><option>1.5</option></select> ×
    </div>
    <p class="sub">Pause on the first frame of EVENT 001 SAVED. Match its number below, or pin the same event on the chart.</p>
    <div class="row">
      <select id="clipMarker" aria-label="Matching telemetry marker"></select>
      <button class="open" id="linkClip">Align here</button>
      <button id="adjustClip">Check second marker</button>
    </div>
    <div class="sub" role="status" id="syncPoints" style="margin:8px 0"></div>
    <div class="row">
      <button id="unlinkClip">Unlink</button>
      <button id="driverNote">Add feedback</button>
    </div>
    <p id="alignment" class="sub" role="status"></p>`;
  panel.after(player);
  if(!sqlite)panel.hidden=true;
  function positionPlayer(){
    $('replayVideo').hidden=!A;
    if(A){
      if(player.parentNode!==$('replayVideo'))$('replayVideo').append(player);
    }else if(panel.nextElementSibling!==player)panel.after(player);
  }
  const timing=$('timing');
  timing.style.cssText='margin:10px 0 0;padding:0 10px';
  function showTiming(){
    if(!timing.open)return;
    const marked=$('markedTiming').checked;
    const a=driveTiming(A,marked), b=driveTiming(B,marked), out=$('intervals');
    out.replaceChildren();
    for(const [name,m] of [['A',a],['B',b]]){
      out.append(row('p',name+' · '+(m?
        m.seconds.toFixed(1)+' s · '+m.hz.toFixed(1)+' Hz · p99 '+m.p99.toFixed(2)+' ms · peak '+
        m.worst.toFixed(2)+' ms · '+m.hitches+' over 33.3 ms':
        'Select a Pro driver run with ≥101 consecutive samples.'+(marked?' Check both markers.':'')),name==='A'?'a':'b'));
    }
    if(!a||!b)return;
    if(A.venue!==B.venue||A.profile!==B.profile){
      out.append(row('p','Match venue and profile before comparing.','b'));return;
    }
    const {loss,tail,warn}=driveComparison(a,b);
    const delta=n=>(n>0?'+':'')+n.toFixed(1)+'%';
    out.append(row('p',(warn?'Check for slowdown · ':'')+'A vs B rate '+delta(-loss)+
      ' · p99 interval '+delta(tail)+' · Repeat three times to check variation.',warn?'b':'sub'));
  }
  timing.ontoggle=showTiming;
  $('markedTiming').onchange=showTiming;

  const movie=$('driveMovie'), status=$('captureState');
  let clip=null, offset=null, scale=1, key='', tick=0, anchors=[];
  const marker=$('clipMarker'), points=$('syncPoints');
  const cache=new Map();
  function identity(){
    return JSON.stringify(['drive-v2',clip.name,clip.size,clip.lastModified,A.session.name]);
  }
  function explain(message){
    $('alignment').textContent=message;
    $('unlinkClip').disabled=offset===null;
    $('driverNote').disabled=offset===null;
    $('linkClip').disabled=!A || !movie.readyState || unit!=='s';
    $('adjustClip').disabled=$('linkClip').disabled || !anchors.length;
  }
  function apply(list){
    if(!Array.isArray(list)||!list.length||list.length>2||
       !list.every(p=>p&&finite(p.log)&&finite(p.video)&&p.video>=0))return false;
    const [a,b]=list;
    let ratio=1;
    if(b){
      if(Math.abs(b.log-a.log)<1)return false;
      ratio=(b.video-a.video)/(b.log-a.log);
      // A pause, cut or wrong marker is not ordinary linear clock drift.
      if(!finite(ratio)||Math.abs(ratio-1)>.02)return false;
    }
    anchors=list;scale=ratio;offset=a.video-ratio*a.log;
    const stamp=p=>'Clip '+p.video.toFixed(3)+' s ↔ log '+p.log.toFixed(3)+' s';
    points.textContent=stamp(a)+(b?'   ·   '+stamp(b)+'   ·   Corrected '+Math.round(1000*((b.video-a.video)-(b.log-a.log)))+' ms':
      '   ·   Optional: pause at a later EVENT, choose its number and check the second marker.');
    return true;
  }
  function restore(){
    showTiming();
    if(!clip)return;
    movie.pause();cancelAnimationFrame(tick);
    positionPlayer();
    offset=null;scale=1;anchors=[];points.textContent='';
    key=A?identity():'';
    marker.replaceChildren(new Option('Pinned sample in A',''));
    if(A){
      for(const run of A.session.runs){
        for(const e of run.events){
          if(e.type!=='mark')continue;
          const stamp=run.c.time_s[e.i];
          marker.add(new Option('EVENT '+String(run.c.marker[e.i]).padStart(3,'0')+' · '+stamp.toFixed(2)+' s',String(stamp)));
        }
      }
    }
    if(key && unit==='s'){
      if(cache.has(key))apply(cache.get(key));
      else try{
        const saved=localStorage.getItem(key);
        if(saved!==null)apply(JSON.parse(saved));
        else{
          const legacy=JSON.stringify(['drive-v1',clip.name,clip.size,clip.lastModified,A.session.name,A.key,A.c.time_s[0]]);
          const old=localStorage.getItem(legacy);
          if(old!==null&&finite(Number(old)))apply([{video:Math.max(0,+old),log:A.c.time_s[0]+Math.max(0,-old)}]);
        }
      }catch{}
    }
    if(offset!==null){
      explain('Saved alignment');
      if(pinned)seekVideo();
      else if(movie.readyState&&!follow(false)){
        const start=A.c.time_s[0]*scale+offset;
        if(start>=0&&start<=movie.duration)movie.currentTime=start;
      }
    }else{
      explain(!A?'Open a driver log to align this video.':unit!=='s'?'Choose a time axis to align.':
        'Pause at a matching moment, choose its event number or pin A, then Align here.');
    }
  }
  function close(){
    movie.pause();cancelAnimationFrame(tick);
    if(movie.src)URL.revokeObjectURL(movie.src);
    movie.removeAttribute('src');
    movie.load();
    clip=null;offset=null;player.hidden=true;$('replayVideo').hidden=true;
  }
  function open(file){
    close();driveReplay.stop();
    clip=file;
    $('clipName').textContent=file.name;
    if(A){driveReplay.show(true);$('clipRate').value=String(+$('replayRate').value)}
    movie.src=URL.createObjectURL(file);
    player.hidden=false;
    restore();
    player.scrollIntoView({block:'nearest'});
  }
  $('replayFile').onchange=$('clipFile').onchange=e=>{
    if(e.target.files.length)open(e.target.files[0]);
    e.target.value='';
  };
  $('closeClip').onclick=close;
  movie.onerror=()=>explain('Video could not be decoded. Try a browser-compatible MP4 or WebM.');
  movie.onloadedmetadata=()=>{
    movie.playbackRate=+$('clipRate').value;
    restore();
  };
  $('clipRate').onchange=e=>movie.playbackRate=+e.target.value;
  function nudge(by){
    movie.pause();
    movie.currentTime=Math.max(0,movie.currentTime+by);
  }
  $('fineBack').onclick=()=>nudge(-1/60);
  $('fineNext').onclick=()=>nudge(1/60);
  $('backClip').onclick=()=>nudge(-.1);
  $('forwardClip').onclick=()=>nudge(.1);
  function align(second){
    if(marker.value===''&&(!pinned||sample(A)<0))return explain('Pick a marker or pin a matching sample in A.');
    driveReplay.stop();movie.pause();
    const log=marker.value===''?A.c.time_s[sample(A)]:Number(marker.value);
    const point={log,video:movie.currentTime};
    if(!apply(second?[anchors[0],point]:[point])){
      explain('Check the event numbers. Use points at least 1 s apart on one uninterrupted clip (up to 2% drift).');
      return;
    }
    cache.set(key,anchors);
    try{localStorage.setItem(key,JSON.stringify(anchors))}catch{points.textContent+=' · This tab only'}
    explain('Aligned');follow();
  }
  $('linkClip').onclick=()=>align(false);
  $('adjustClip').onclick=()=>align(true);
  $('unlinkClip').onclick=()=>{
    movie.pause();offset=null;scale=1;anchors=[];points.textContent='';
    cache.set(key,null);
    try{localStorage.setItem(key,'null')}catch{return explain('Unlinked for this tab only.')}
    explain('Unlinked. Pin a sample or pick a marker to align again.');
  };

  function follow(allowSwitch=true){
    if(offset===null || !movie.readyState || unit!=='s')return false;
    let i=driveIndex(A.c.time_s,movie.currentTime,offset,scale);
    if(i<0&&allowSwitch){
      // A continuous recording may span several laps in the same driver CSV.
      const log=(movie.currentTime-offset)/scale;
      const index=runs.findIndex(r=>r.session===A.session&&r.c.time_s[0]<=log&&r.c.time_s.at(-1)>=log);
      if(index>=0){
        switching=true;
        try{$('first').value=String(index);choose()}finally{switching=false}
        i=driveIndex(A.c.time_s,movie.currentTime,offset,scale);
      }
    }
    $('driverNote').disabled=i<0;
    if(i<0){
      $('alignment').textContent='Video outside the aligned run. Cursor held.';
      return false;
    }
    const x=A.x[i];
    if(!pinned || cursor!==x){
      pinned=true;cursor=x;
      if(x<lo||x>hi)zoom(x-(hi-lo)*.2,x+(hi-lo)*.8);
      else cursorLayer();
    }
    $('alignment').textContent='A · '+A.c.time[i].toFixed(3)+' s   /   Video · '+movie.currentTime.toFixed(3)+' s';
    return true;
  }
  function animate(){
    follow();
    if(!movie.paused && offset!==null)tick=requestAnimationFrame(animate);
  }
  movie.onplay=()=>{cancelAnimationFrame(tick);animate()};
  movie.onseeked=()=>follow();
  movie.onpause=()=>{cancelAnimationFrame(tick);if(!movie.seeking)follow()};
  function seekVideo(){
    if(offset===null||!pinned||unit!=='s'||sample(A)<0||!movie.readyState)return;
    cancelAnimationFrame(tick);
    const t=A.c.time_s[sample(A)]*scale+offset;
    movie.pause();
    if(!finite(t)||t<0 || t>movie.duration){
      $('driverNote').disabled=true;
      $('alignment').textContent='Selected sample outside the clip.';
      return;
    }
    movie.currentTime=t;
  }
  let switching=false;
  window.addEventListener('drive-axis',()=>{
    if(switching){showTiming();return}
    const before=player.parentNode;
    restore();
    if(clip&&A&&player.parentNode!==before)driveReplay.show(true);
  });
  driveReplay.bind({
    video:movie,
    linked:()=>offset!==null&&unit==='s',
    rate:v=>{$('clipRate').value=String(v);movie.playbackRate=v},
    play:()=>{
      const t=A.c.time_s[sample(A)]*scale+offset;
      if(!finite(t)||t<0||t>movie.duration)return explain('Selected sample outside the clip. Scrub into the recorded section.');
      if(Math.abs(movie.currentTime-t)>.06)movie.currentTime=t;
      movie.play().catch(()=>explain('Press Play in the video to resume.'));
    }
  });
  window.addEventListener('drive-sample',seekVideo);
  plot.addEventListener('pointerup',seekVideo);
  plot.addEventListener('keydown',e=>{if(e.key.startsWith('Arrow'))seekVideo()});
  xy.addEventListener('click',seekVideo);
  $('driverNote').onclick=()=>{
    movie.pause();
    if(!follow())return;
    if(dirty||editing){
      $('journal').open=true;
      statusNote('Save or clear this draft before adding video feedback.');
      $('journal').scrollIntoView();return;
    }
    startEntry();
    showLinks([links[0]]);
    $('kind').value='Simulator';
    $('subject').value='Driver feedback · '+A.c.time[sample(A)].toFixed(3)+' s';
    $('changes').value='Video at '+movie.currentTime.toFixed(3)+' s\n';
    dirty=true;$('journal').open=true;
    $('changes').focus();
  };

  // Request a destination and a window on separate user gestures. Bound pending
  // writes so a slow disk cannot silently consume the machine's memory.
  const dest=$('destination'), start=$('recordDrive'), stop=$('stopDrive');
  const quality=$('quality'), sound=$('sound');
  const supported=window.showSaveFilePicker && navigator.mediaDevices?.getDisplayMedia && window.MediaRecorder;
  const mime=supported && ['video/mp4;codecs=avc1.42002a,mp4a.40.2','video/webm;codecs=vp8,opus']
    .find(type=>MediaRecorder.isTypeSupported(type));
  const ext=mime && mime.startsWith('video/mp4')?'mp4':'webm';
  let handle=null, busy=false, recorder=null;
  function idle(message){
    busy=false;handle=null;recorder=null;
    start.disabled=stop.disabled=true;
    dest.disabled=!mime;
    quality.disabled=sound.disabled=!mime;
    status.textContent='Video off · '+message;
  }
  if(!sqlite){
    for(const el of [dest,start,stop,quality,sound.parentElement,status])el.hidden=true;
  }
  idle(mime?'Choose a new local file, then select only the game window. No microphone.':
    'Use desktop Edge or Chrome for capture, or open a local clip.');
  dest.onclick=async()=>{
    dest.disabled=true;start.disabled=true;
    try{
      handle=await window.showSaveFilePicker({
        suggestedName:'Drive-'+new Date().toISOString().replace(/[:.]/g,'-')+'.'+ext,
        types:[{description:'Drive video',accept:{['video/'+ext]:['.'+ext]}}],excludeAcceptAllOption:true
      });
      if((await handle.getFile()).size)throw Error('Choose an empty file to avoid replacing a clip.');
      dest.disabled=start.disabled=false;
      status.textContent='Video off · '+handle.name+' · Start and select only the game window.';
    }catch(e){idle(e.name==='AbortError'?'Cancelled.':e.message)}
  };
  function end(){
    stop.disabled=true;
    if(recorder && recorder.state!=='inactive')recorder.stop();
    recorder?.stream.getTracks().forEach(t=>t.stop());
  }
  stop.onclick=end;
  window.addEventListener('beforeunload',e=>{
    if(busy){e.preventDefault();e.returnValue=true}
  });
  start.onclick=async()=>{
    if(!handle||busy)return;
    busy=true;
    dest.disabled=start.disabled=quality.disabled=sound.disabled=true;
    movie.pause();
    const height=quality.value==='720'?720:1080, fps=quality.value==='60'?60:30;
    let stream,file,timer,failed='',pending=0,bytes=0,writes=Promise.resolve();
    try{
      stream=await navigator.mediaDevices.getDisplayMedia({
        video:{displaySurface:'window',height:{max:height},width:{max:height===720?1280:1920},frameRate:{max:fps}},
        audio:sound.checked,selfBrowserSurface:'exclude',monitorTypeSurfaces:'exclude'
      });
      const track=stream.getVideoTracks()[0];
      if(track.getSettings().displaySurface && track.getSettings().displaySurface!=='window')
        throw Error('Select a game window only.');
      file=await handle.createWritable();
      if(track.readyState==='ended')throw Error('Sharing ended before capture started.');
      recorder=new MediaRecorder(stream,{mimeType:mime,videoBitsPerSecond:height===720?4500000:fps===60?15000000:8500000});
      const started=performance.now();
      const settings=track.getSettings();
      const size=settings.width && settings.height?settings.width+'×'+settings.height:height+'p target';
      const audio=stream.getAudioTracks().length?'shared audio':'silent';
      let drops;
      function health(elapsed=performance.now()-started){
        if(track.readyState==='live')drops=track.stats?.droppedFrames;
        return Math.round(elapsed/1000)+' s · '+size+
          ' · '+audio+' · '+(bytes/1048576).toFixed(2)+' MiB'+
          (Number.isFinite(drops)?' · capture drops '+drops+(drops?' — try lower quality':''):' · drop count unavailable')+
          (pending>2?' · slow disk':'');
      }
      recorder.ondataavailable=e=>{
        if(!e.data.size||failed)return;
        if(pending>=8){failed='Disk too slow. Saved only the beginning.';end();return}
        ++pending;
        writes=writes.then(async()=>{
          await file.write(e.data);
          bytes+=e.data.size;
          --pending;
        }).catch(err=>{failed='Write failed. Check free disk space. '+err.message;end()});
      };
      recorder.onerror=e=>{failed=e.error?.message||'Encoder error.';end()};
      recorder.onstop=async()=>{
        clearInterval(timer);
        const elapsed=performance.now()-started;
        end();
        status.textContent='Saving… Keep this tab open.';
        try{
          await writes;
          await file.close();
          const saved=await handle.getFile();
          if(!saved.size)throw Error('No video data received.');
          idle((failed||'Saved '+saved.name)+' · '+health(elapsed));
          open(saved);
        }catch(err){idle('Could not finish recording. '+err.message)}
      };
      track.onended=()=>{if(recorder?.stream===stream)end()};
      recorder.start(1000);
      stop.disabled=false;
      const report=()=>status.textContent='Recording · '+health();
      report();timer=setInterval(report,1000);
    }catch(e){
      stream?.getTracks().forEach(t=>t.stop());
      if(file)await file.abort().catch(()=>{});
      idle(e.name==='NotAllowedError'?'Sharing cancelled or blocked.':e.message);
    }
  };
})();
