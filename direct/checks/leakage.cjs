// Feed the actual stereo cues into a model of the speaker mic path.
// These are simulated gains, not a measured Quest transfer function.
const fs=require('node:fs'),path=require('node:path');
const input=require('../../public/breath-input.js');
require('../../public/breath-rounds.js');require('../../public/breath-phases.js');
const {createLiveBreath}=require('../../public/live-breath.js');
const sr=48000;
function biquad(freq,hi,q=1) {
  const w=2*Math.PI*freq/sr,c=Math.cos(w),a=Math.sin(w)/(2*10**(q/20)),k=(1+(hi?c:-c))*.5;
  let x1=0,x2=0,y1=0,y2=0;
  return x=>{const y=(k*(x+(hi?-2:2)*x1+x2)+2*c*y1-(1-a)*y2)/(1+a);
    x2=x1;x1=x;y2=y1;y1=y;return y};
}
for(const name of (process.argv.length>2 ? process.argv.slice(2) : ['serene','return'])) {
  const pcm=fs.readFileSync(name.endsWith('.pcm') ? name : path.join(__dirname,'..',name+'.pcm'));
  const samples=new Float32Array(pcm.length/2);
  const a=biquad(650,true),b=biquad(610,true),c=biquad(2800,false);
  const hp=[1,2,3].map(()=>biquad(900,true,-3.01));
  const filter=x=>c(hp[2](hp[1](hp[0](b(a(x))))));
  let prev=0;
  for(let i=0;i<pcm.length;i+=4){
    const x=(pcm.readInt16LE(i)+pcm.readInt16LE(i+2))/65536;
    samples[i/2]=filter((x+prev)*.5);samples[i/2+1]=filter(x);prev=x;
  }
  for(const mouth of [false,true])for(const leak of [.01,.032,.10,.20])for(const addBreath of [false,true]){
    const voice=input.createVoiceGuard(sr),live=createLiveBreath({direct:true,mouth});
    live.start();let seed=21,n=0;const data=new Float32Array(1024);
    for(let i=0;i+1024<samples.length;i+=800){
      let sum=0;
      for(let j=0;j<data.length;j++){
        seed=(Math.imul(seed,1664525)+1013904223)>>>0;
        // Simulate a soft broadband breath in the filtered signal for 0.9s.
        const scale=addBreath&&(i+j)>sr*4&&(i+j)<sr*4.9?.0011:.00018;
        const v=data[j]=leak*samples[i+j]+scale*(seed/2147483648-1);
        sum+=v*v;
      }
      const level=Math.sqrt(sum/data.length);
      const interference=voice.inspect(data,level,.000178,i/48);
      const r=live.update(i/sr,{on:.000334,off:.000178,level,ambient:.00010,wide:false,interference,low:.00004,high:.0001});
      if(r.active)n++;
    }
    const count=live.summary().breaths;
    console.log(name,mouth?'mouth':'general',leak,addBreath?'one breath':'music only','count',count,'active frames',n);
    if(count!==Number(addBreath)||n>(addBreath?80:0))process.exitCode=1;
  }
}
