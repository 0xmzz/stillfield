// Local Web Audio backup for Direct's native mixer. Both voices share the
// engine's cue gate. No oscillators or surf reach the output on ordinary breaths.
(function(root) {
  'use strict';
  function createLiveBreathAudio(ctx, options={}) {
    const phones=!!options.headphones;
    const sources=[];
    const gain=(v,to)=>{
      const node=ctx.createGain();node.gain.value=v;node.connect(to);return node;
    };
    const oscillator=(hz,amount,to)=>{
      const node=ctx.createOscillator();node.frequency.value=hz;
      node.connect(gain(amount,to));node.start();sources.push(node);return node;
    };
    const filter=(type,hz,to)=>{
      const node=ctx.createBiquadFilter();node.type=type;
      node.frequency.value=hz;node.Q.value=-3;node.connect(to);return node;
    };
    const limiter=ctx.createDynamicsCompressor();
    limiter.threshold.value=-16;limiter.knee.value=6;limiter.ratio.value=12;
    limiter.attack.value=.004;limiter.release.value=.28;
    const output=ctx.createWaveShaper();
    output.curve=Float32Array.from({length:4097},(_,i)=>.31*Math.tanh((i/2048-1)/.31));
    output.connect(options.destination||ctx.destination);limiter.connect(output);
    const master=gain(0,limiter);
    const stereo=ctx.createChannelMerger(2);stereo.connect(master);
    // Three low harmonic beds rotate between passages. They stay below the
    // speaker mic guard and become more distinct on headphones.
    const motifBus=gain(0,master), bloomBus=gain(0,master);
    const controlled=(hz,amount,bus)=>{
      const node=ctx.createOscillator(),amp=gain(amount,bus);
      node.frequency.value=hz;node.connect(amp);node.start();sources.push(node);
      return {node,amp};
    };
    const motifSets=[[220,277,330],[196,262,330],[174,233,349]];
    const motif=motifSets[0].map(hz=>controlled(hz,.14,motifBus));
    const bloom=[396,528].map(hz=>controlled(hz,.18,bloomBus));
    // A slowly drifting swell runs independently of the subtle pulse. Different
    // loop durations avoid an obvious repeat or a sudden simultaneous seam.
    const texture=gain(.8,master);
    oscillator(.099,.17,texture.gain);oscillator(.057,.085,texture.gain);
    const high=phones?1250:355;
    const shore=filter('lowpass',high,filter('lowpass',high,filter('lowpass',high,texture)));
    const wash=filter('highpass',68,shore);
    let seed=1803653;
    const noise=()=>{
      seed=(Math.imul(seed,1664525)+1013904223)>>>0;
      return seed/2147483648-1;
    };
    for(const seconds of [7.23,11.31]){
      const buffer=ctx.createBuffer(1,Math.floor(ctx.sampleRate*seconds),ctx.sampleRate);
      const data=buffer.getChannelData(0);let deep=0;
      for(let i=0;i<data.length;i++){
        const white=noise();deep=deep*.983+white*.017;
        data[i]=.38*white+1.6*deep;
      }
      const node=ctx.createBufferSource();node.buffer=buffer;node.loop=true;
      node.connect(gain(phones?.28:.39,wash));node.start();sources.push(node);
    }
    const hum=gain(.028,master);
    oscillator(120,.68,hum);oscillator(240,.28,hum);
    const l=ctx.createGain(),r=ctx.createGain();
    l.connect(stereo,0,0);r.connect(stereo,0,1);
    const left=oscillator(180,.024,l);
    let slow;
    if(phones)slow=oscillator(186,.024,r);
    else{
      left.connect(gain(.024,r));
      slow=oscillator(6,.085,l.gain);slow.connect(gain(.085,r.gain));
    }
    const glide=(param,value,time)=>{
      const t=ctx.currentTime;
      if(param.cancelAndHoldAtTime)param.cancelAndHoldAtTime(t);
      else{const current=param.value;param.cancelScheduledValues(t);param.setValueAtTime(current,t);}
      param.linearRampToValueAtTime(value,t+time);
    };
    let cue=0,stopped=false,voicing=-1;
    function update({breath}){
      if(stopped)return;
      const next=breath?.cue||0;
      if(cue===next)return;
      if(!cue||!next)glide(master.gain,next?.63:0,next?3:1.45);
      if(next===1 && cue===0){
        voicing=(voicing+1)%motifSets.length;
        motif.forEach((tone,i)=>glide(tone.node.frequency,motifSets[voicing][i],2.7));
        glide(motifBus.gain,phones?.30:.025,2.7);
        glide(bloomBus.gain,0,1.0);
      }else if(next===2 && cue!==2){
        // A short, separate resonant arrival marks the recovery hold, then
        // recedes while the continuous wave bed remains present.
        glide(bloom[0].node.frequency,phones?396:330,1.0);
        glide(bloom[1].node.frequency,phones?528:440,1.0);
        glide(bloomBus.gain,phones?.27:.018,.38);
        const t=ctx.currentTime;
        if(bloomBus.gain.setValueAtTime)bloomBus.gain.setValueAtTime(phones?.27:.018,t+.45);
        if(bloomBus.gain.linearRampToValueAtTime)bloomBus.gain.linearRampToValueAtTime(phones?.035:.004,t+3.1);
      }else if(!next){
        glide(motifBus.gain,0,1.0);glide(bloomBus.gain,0,1.0);
      }
      if(next){
        const back=next===2;
        glide(slow.frequency,(phones?180:0)+(back?3:6),2.5);
        glide(shore.frequency,back?high*.72:high,2.7);
        glide(hum.gain,back?.022:.028,2.7);
      }
      cue=next;
    }
    function stop(){
      if(stopped)return;
      stopped=true;
      for(const src of sources){try{src.stop();src.disconnect();}catch(_){}}
      output.disconnect();
    }
    return {update,stop,dispose:stop,limiter,output};
  }
  root.createLiveBreathAudio=createLiveBreathAudio;
})(globalThis);
