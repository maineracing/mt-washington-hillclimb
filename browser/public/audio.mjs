// Synthesized combustion harmonics plus a filtered gravel and wind noise bed.
export class Engine{
  start(){
    if(!window.AudioContext)return
    clearTimeout(this.timer)
    if(this.ctx){this.ctx.resume().catch(()=>{});return}
    const ctx=this.ctx=new AudioContext()
    const gain=this.gain=ctx.createGain(),filter=this.filter=ctx.createBiquadFilter()
    filter.type='lowpass';filter.connect(gain);gain.gain.value=0;gain.connect(ctx.destination)
    this.tones=[1,2,4,6].map((multiple,i)=>{
      const source=ctx.createOscillator(),mix=ctx.createGain()
      source.type=i===1?'sawtooth':'triangle'
      mix.gain.value=[.5,.56,.19,.085][i]
      source.connect(mix);mix.connect(filter);source.start()
      return {source,multiple}
    })
    const clip=ctx.createBuffer(1,ctx.sampleRate,ctx.sampleRate)
    const data=clip.getChannelData(0)
    for(let i=0;i<data.length;i++)data[i]=Math.random()*2-1
    const wind=ctx.createBufferSource(),level=this.wind=ctx.createGain()
    wind.buffer=clip;wind.loop=true;wind.connect(level);level.connect(filter);wind.start()
  }
  silence(){
    if(!this.ctx)return
    clearTimeout(this.timer)
    this.gain.gain.setTargetAtTime(0,this.ctx.currentTime,.015)
    this.timer=setTimeout(()=>this.ctx.suspend().catch(()=>{}),100)
  }
  play(run){
    if(!this.ctx)return
    const t=this.ctx.currentTime
    for(const {source,multiple} of this.tones)source.frequency.setTargetAtTime(run.rpm/60*multiple,t,.024)
    this.filter.frequency.setTargetAtTime(240+run.rpm*.06+run.throttle*530,t,.08)
    this.wind.gain.setTargetAtTime(run.v*(run.off?.055:.009),t,.04)
    this.gain.gain.setTargetAtTime(run.shift?.025:.085+run.throttle*.085,t,.014)
  }
}
