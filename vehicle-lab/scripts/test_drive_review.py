"""Headless integration test with a synthetic canvas and a temporary browser profile."""
from http.server import ThreadingHTTPServer
import os
from pathlib import Path
import queue
import subprocess
import tempfile
import threading

from notebook import Handler

TEST = b"""
(async()=>{
  const wait=ms=>new Promise(resolve=>setTimeout(resolve,ms));
  const check=(ok,label)=>{if(!ok)throw Error(label)};
  const until=async(fn,label)=>{
    for(let i=0;i<120;i++){if(fn())return;await wait(50)}
    throw Error(label+' '+$('captureState').textContent+' '+$('alignment').textContent);
  };
  const send=result=>fetch('/result',{method:'POST',body:result});
  try {
    await wait(300);
    check($('recordDrive').disabled && $('stopDrive').disabled,'initial off');
    const csv=['time_s,x_m,y_m,speed_m_s,vx_m_s,vy_m_s,yaw_deg,throttle,brake,steer,setup_revision,lap,dt_s,physics_step,marker',
      ...Array.from({length:401},(_,i)=>[i/100,i,0,20,20,0,0,0,0,0,1,0,.01,i,i===100?1:i===300?2:0])].join('\\n');
    await loadFiles([new File([csv],'driver.csv')]);
    check(A && !A.pro,'driver log '+$('notice').textContent);
    $('showReplay').click();
    check(!$('replayBody').hidden && $('replaySeek').max==='400','replay setup');
    pinned=true;cursor=A.x.at(-1)+1;
    check(sample(A)===-1,'pin outside A');
    $('playReplay').click();
    check(sample(A)===0,'restart out-of-range playback');
    await until(()=>sample(A)>6,'standalone playback');
    $('playReplay').click();
    $('replaySeek').value='120';
    $('replaySeek').dispatchEvent(new Event('input'));
    $('stepBack').click();
    check(sample(A)===119 && $('replaySeek').value==='119','step');
    $('stepNext').click();
    check(sample(A)===120,'step forward');
    const m=driveTiming(A);
    check(m.hz===100 && m.p99===10 && m.hitches===0,'timing');
    check(driveTiming(A,true).seconds===2,'marker window');
    check(!driveTiming({...A,pro:true}),'reject solver');
    const steps=A.c.physics_step;
    steps[15]=NaN;
    check(!driveTiming(A),'reject standard and mixed runs');
    steps[15]=15;
    check(driveComparison({...m,hz:91},m).warn && !driveComparison(m,m).warn,'threshold');
    check(driveIndex(A.c.time,.1,.2)===-1 && driveIndex(A.c.time,1.5,.5)===100,'offset');
    $('timing').open=true;
    await until(()=>$('intervals').textContent.includes('100.0 Hz'),'timing panel');
    const fs=await navigator.storage.getDirectory();
    let handle;
    window.showSaveFilePicker=async options=>handle=await fs.getFileHandle(options.suggestedName,{create:true});
    const canvas=document.createElement('canvas');
    canvas.width=640;canvas.height=360;
    const ctx=canvas.getContext('2d');
    const paint=setInterval(()=>{ctx.fillStyle='black';ctx.fillRect(0,0,640,360);
      ctx.fillStyle='white';ctx.fillText(String(performance.now()),30,50)},33);
    let stream;
    navigator.mediaDevices.getDisplayMedia=async()=>{throw new DOMException('cancel','NotAllowedError')};
    await $('destination').onclick();
    await $('recordDrive').onclick();
    check($('stopDrive').disabled && $('captureState').textContent.includes('cancelled'),'cancel');
    navigator.mediaDevices.getDisplayMedia=async options=>{
      check(options.audio===false && options.video.height.max===720 && options.video.frameRate.max===30,'low preset');
      return stream=canvas.captureStream(30);
    };
    await $('destination').onclick();
    await $('recordDrive').onclick();
    check(!$('stopDrive').disabled,'recording '+$('captureState').textContent);
    await wait(2200);
    $('stopDrive').click();
    clearInterval(paint);
    const movie=$('driveMovie');
    await until(()=>movie.readyState>=1,'clip metadata');
    check(!$('captureState').textContent.includes('undefined'),'resolution');
    check(!stream.active && $('stopDrive').disabled && (await handle.getFile()).size>0,'save and stop');
    movie.currentTime=.4;
    await until(()=>!movie.seeking,'first seek');
    cursor=A.x[100];pinned=true;
    $('linkClip').click();
    movie.currentTime=.9;
    await until(()=>sample(A)===150,'video to telemetry '+movie.duration);
    $('driverNote').click();
    check(links[0].time_s===1.5 && $('changes').value.includes('0.900'),'linked draft');
    $('changes').value+='Synthetic feedback';
    await $('entry').onsubmit({preventDefault(){}});
    check(entries[0]?.links[0].time_s===1.5,'saved note '+$('noteStatus').textContent);
    cursor=A.x[180];pinned=true;window.dispatchEvent(new Event('drive-sample'));
    await until(()=>Math.abs(movie.currentTime-1.2)<.002 && !movie.seeking,'telemetry to video');
    $('closeClip').click();
    const transfer=new DataTransfer();
    transfer.items.add(await handle.getFile());
    $('clipFile').files=transfer.files;
    $('clipFile').dispatchEvent(new Event('change'));
    await until(()=>movie.readyState>=1 && Math.abs(movie.currentTime-1.2)<.002,'restore');
    await revisit(entries[0]);
    await until(()=>sample(A)===150 && Math.abs(movie.currentTime-.9)<.002 && !movie.seeking,'note to clip');
    movie.muted=true;
    await movie.play();
    await until(()=>sample(A)>155,'playback');
    movie.pause();
    $('unlinkClip').click();
    check($('driverNote').disabled,'unlink');
    // Two events across a lap boundary in a nonzero session clock.
    const pair=csv.split('\\n').map((line,i)=>{
      if(!i)return line;
      const fields=line.split(',');
      fields[0]=String(40+(i-1)/100);
      fields[11]=i>101?'1':'0';
      fields[14]=i===21?'7':i===141?'8':'0';
      return fields.join(',');
    }).join('\\n');
    await loadFiles([new File([pair],'paired.csv')]);
    const first=runs.find(r=>r.session.name==='paired.csv'&&r.lap===0);
    refresh(first,null);
    check($('clipMarker').options.length===3,'all session markers');
    movie.currentTime=.3;
    await until(()=>!movie.seeking,'start sync');
    $('clipMarker').value='40.2';$('linkClip').click();
    check(sample(A)===20,'first marker');
    movie.currentTime=1.512;
    await until(()=>!movie.seeking && A.lap===1,'switch laps');
    $('clipMarker').value='41.4';$('adjustClip').click();
    check($('syncPoints').textContent.includes('12 ms') && sample(A)===39,'second marker');
    refresh(first,null);
    await until(()=>!movie.seeking,'restore cross lap');
    $('replaySeek').value='80';
    $('replaySeek').dispatchEvent(new Event('input'));
    await until(()=>!movie.seeking&&Math.abs(movie.currentTime-.906)<.002,'corrected seek');
    $('clipMarker').value='41.4';$('adjustClip').click();
    check($('alignment').textContent.includes('2%'),'reject incorrect pair');
    $('unlinkClip').click();
    pinned=true;cursor=A.x.at(-1)+1;
    check(sample(A)===-1,'pin outside A');
    $('playReplay').click();
    check(sample(A)===0,'restart out-of-range playback');
    await until(()=>A.lap===1 && sample(A)>1,'telemetry lap transition');
    $('playReplay').click();
    $('journal').open=true;
    startEntry();
    check(links.length>0,'current session linked');
    for(const name of [...sessions.keys()])removeSession(name);
    check(!A&&!links.length,'closed sessions cleared from new note');
    await send('PASS '+movie.currentSrc.split(':')[0]+' '+handle.name+' '+$('captureState').textContent);
  } catch(e){await send('FAIL '+e.message+' '+e.stack)}
})();
"""


class Synthetic(Handler):
    def reply(self, data, mime="application/json"):
        if mime == "text/html":
            data = data.replace(b"</body>", b"<script>" + TEST + b"</script></body>")
        super().reply(data, mime)

    def do_POST(self):
        if self.path != "/result" or not self.allowed():
            return self.send_error(403)
        self.server.result.put(self.rfile.read(int(self.headers["Content-Length"])).decode())
        self.reply({})


def main():
    exe = os.environ.get("CHROMIUM", "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe")
    with tempfile.TemporaryDirectory() as temp, ThreadingHTTPServer(("127.0.0.1", 0), Synthetic) as server:
        server.logs = Path(temp)
        server.db = server.logs / "test.db"
        server.result = queue.Queue()
        threading.Thread(target=server.serve_forever, daemon=True).start()
        args = [exe, "--headless=new", "--no-first-run", "--disable-sync", "--disable-background-networking",
                "--disable-gpu", "--user-data-dir="+str(server.logs / "profile"),
                f"http://127.0.0.1:{server.server_port}/"]
        with subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) as browser:
            try:
                result = server.result.get(timeout=35)
                if not result.startswith("PASS"):
                    raise AssertionError(result)
                print(result)
            finally:
                browser.terminate()
                browser.wait(timeout=10)
                server.shutdown()


if __name__ == "__main__":
    main()
