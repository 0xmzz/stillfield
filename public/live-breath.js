(function(root){
  'use strict';
  const unit=x=>Math.max(0,Math.min(1,x));
  const ease=(a,b,dt,tau)=>a+(b-a)*(1-Math.exp(-dt/tau));
  const median=a=>{
    if(!a.length)return null;
    const b=a.slice().sort((x,y)=>x-y),i=Math.floor(b.length/2);
    return b.length%2?b[i]:(b[i-1]+b[i])*.5;
  };
  const roundTime=x=>Number.isFinite(x)?+x.toFixed(2):null;
  // Two overlapping parts share a clock with the curtains of light. They
  // run through the whole session, independent of how long a gap lasts.
  const ground=[293.665,220,246.942,196,220,293.665,329.628,293.665,246.942,220,196,220];
  const dawn=[246.942,293.665,329.628,293.665,196,246.942,220,246.942,293.665,329.628,293.665,246.942];
  function lakeSong(t,returning){
    const notes=returning?dawn:ground;
    const beat=t*.79+.21*Math.sin(t*.51)+.14*Math.sin(t*.22);
    const i=Math.floor(beat/2)*2,j=Math.floor((beat+1)/2)*2-1;
    const swell=x=>Math.sin(Math.PI*x*.5)**2;
    return {left:notes[i%notes.length],right:notes[(j+notes.length)%notes.length],
      a:swell(beat-i),b:swell(beat-j)};
  }
  // Event-driven, shared audio and light envelopes. Nothing is scheduled at
  // a hold duration or set count. A new gesture replaces the previous phrase.
  function phraseAt(kind,age,tail=1.6){
    if((kind!=='in'&&kind!=='out')||!Number.isFinite(age)||age<0)return null;
    const smooth=x=>{const f=unit(x);return f*f*(3-2*f);};
    const out=kind==='out';
    const length=out?2.75+Math.max(.5,Math.min(2.4,tail))*.28:2.55;
    if(age>=length)return null;
    const progress=age/length;
    const bloom=smooth(age/(out?.57:.48))*(1-smooth((progress-.22)/.78));
    const resolve=smooth((age-(out?.27:.08))/(out?.53:.43));
    return {out,progress,bloom,resolve};
  }
  function reference(records,options){
    const samples=[];
    for (const record of records){
      const b=record.result?.timing?.breath,o=record.options;
      if(!b||o?.mode!=='breathe'||record.status!=='complete'||b.losses||o.side!==options.side||
         o.kind!==options.kind||o.hear!==options.hear||o.headphones!==options.headphones)continue;
      for(const row of (b.sets||[]).slice().reverse()){
        if(row.breaths>=3&&Number.isFinite(row.typical)&&row.typical>0)samples.push(row.typical);
        if(samples.length>=12)break;
      }
      if(samples.length>=12)break;
    }
    return median(samples);
  }
  function createLiveBreath(options={}) {
    const single=options.hear==='single';
    const profile=single?null:options.profile;
    const direct=options.direct===true;
    const mouth=!!(profile?.mouth||options.mouth);
    const segmenter=()=>root.createBreathPhases({hear:options.hear||'both',profile,mouth,
      sync:true, direct, reverseDirections:direct&&!!options.reverseDirections, startHold:direct?.035:.04, confirm:.16,
      // Mouth mode retains the softer end of an exhale long enough for the
      // envelope and duration readout to include it.
      hang:mouth?.22:(direct?.19:.105), dip:direct?.13:.22, merge:direct?1.05:.7});
    let phases=segmenter();
    const gapForSet=7.5;
    const rounds=root.createBreathRounds({live:true, gap:3.0, falseAlarm:gapForSet,minBreaths:1});
    let last=null,level=0,fill=0,reference=0,peak=0,activeTime=0,energy=0,weight=0;
    let soundScale=0,strokeOnset=false;
    let lastSignal=null,prepared=false,ever=false,clock=0,phase='listening',direction='unknown';
    let hasInput=false,round=1,events=0,quietCancels=0,losses=0,ribTime=0,unavailable=0;
    let oldRoundState=null,returnAt=-Infinity,previousDirection='unknown',lastDirection=-Infinity;
    let sessionStart=true,started=false,hadRibs=false,synced=profile?6:0,air=0,target=0,atStart=0,strokeScale=0;
    let lastLength=0,quietSeconds=0,prevGap=null,part=null,from=null,phaseTime=0;
    let quietBasis='sound',lastSoundEnd=null,directionKnown=false;
    let lastCycle=null,period=null,wasActive=false;
    const series=[],ranges={in:0,out:0,breath:0},lengths={in:[],out:[],breath:[]};
    const cycles=[],tailTimes=[];
    let maxStrength=0;
    const empty=()=>({quiet:null,quietBasis:null,unpaired:false,returnQuiet:null,sounds:[],in:[],out:[],periods:[],strengths:[]});
    let set=empty(),tail=1.6,drop=false,releaseAt=-Infinity,outStarted=false;
    let phrase=null,phraseStart=0,phraseTail=tail,digitalQuiet=false;
    let interference=false,guardUntil=-Infinity;
    let voiceSeconds=0,weakSeconds=0,signalSeconds=0,quietMusicSeconds=0,returns=0;
    function setSummary(number,breaths) {
      return {round:number,breaths,quiet:roundTime(set.quiet),quietBasis:set.quietBasis||null,unpaired:set.unpaired,returnQuiet:roundTime(set.returnQuiet),strength:median(set.strengths),
        in:roundTime(median(set.in)),out:roundTime(median(set.out)),sound:roundTime(median(set.sounds)),
        typical:roundTime(median(set.out.length?set.out:set.sounds)),cycle:roundTime(median(set.periods))};
    }
    function interrupt(){
      phases.interrupt();rounds.interrupt();lastSignal=last=null;
      peak=level=fill=energy=weight=activeTime=0;direction=previousDirection='unknown';
      lastDirection=returnAt=-Infinity;hasInput=hadRibs=false;phase='listening';oldRoundState=null;
      air=target=atStart=phaseTime=quietSeconds=soundScale=0;from=part=lastCycle=null;wasActive=false;
      strokeOnset=false;
      quietBasis='sound';lastSoundEnd=null;directionKnown=false;
      period=null;releaseAt=-Infinity;drop=outStarted=false;
      phrase=null;digitalQuiet=false;interference=false;guardUntil=-Infinity;
      // The native Direct path relies on the calibrated acoustic profile; its
      // first six strokes must not be overwritten by browser-style alternation.
      if(started && !single && !direct && synced<6)phases.anchorNext(synced%2?'out':'in');
    }
    function start(previous){phases=segmenter();started=true;interrupt();sessionStart=true;clock=0;
      if(previous>0)tail=Math.max(.55,Math.min(3.8,previous));
    }
    function update(t,reading,rib) {
      drop=false;
      if(last!==null && (t-last>.55 || t<last))interrupt();
      const dt=last===null?0:Math.min(.2,Math.max(0,t-last));
      last=t;
      const valid=reading && reading.status!=='unavailable' && reading.on>0 && Number.isFinite(reading.on) && Number.isFinite(reading.level);
      const ribValid=!!(rib?.available && Number.isFinite(rib.depth));
      if(!valid) {
        if(phase!=='unavailable'){losses++;interrupt();last=t;}
        unavailable+=dt;phase='unavailable';
        return snapshot(false,false,'mic');
      }
      if(phase==='unavailable')interrupt();
      digitalQuiet=!!reading.digitalQuiet&&!ribValid;
      interference=!!reading.interference&&!ribValid;
      if(interference){
        guardUntil=clock+2;
        reading={...reading,level:0,onset:false,shape:null};
      }
      // Fricatives before a vowel can last longer than the ordinary attack
      // check. Wait a little longer on a new entrance, but retain its onset.
      if(clock<guardUntil||lastSignal===null||quietSeconds>.7)
        reading={...reading,cautious:true,afterVoice:clock<guardUntil-.75};
      if(profile)reading={...reading,on:reading.on*profile.scale,off:reading.off*profile.scale};
      if(started&&!ribValid){
        if(interference)voiceSeconds+=dt;
        else if(reading.level>=reading.on)signalSeconds+=dt;
        else if(reading.level>reading.off)weakSeconds+=dt;
      }
      clock+=dt;hasInput=true;
      // Permit a new inhale even when the previous exhale was inaudible.
      // Preserve a clearly learned in -> out pair across a pause at the top.
      const gapAfterIn=part==='in'&&!ribValid;
      const prior=gapAfterIn?phases.read():null;
      const uncertainTop=!direct&&prior?.mode==='learned'&&prior.feature!=='loud';
      if(!single && !ribValid && oldRoundState?.phase==='hold' && quietSeconds>=gapForSet){
        if(uncertainTop)reading={...reading,resume:true};
        else phases.anchorNext('in');
      }
      if(direct&&mouth&&oldRoundState?.phase==='recover')reading={...reading,recovering:true};
      const heard=phases.update(clock,reading);
      // The Quest correction controls see confirmed microphone segments.
      // Keep user feedback separate from the detector, pairing and gap clocks.
      const visual=direct && !single && !ribValid && options.onStroke?.(
        t,reading,heard,oldRoundState?.phase||'breathe',clock<guardUntil);
      strokeOnset=!!heard.confirmed&&(!heard.continuation||!mouth);
      if(heard.confirmed) {
        if(strokeOnset){air=0;atStart=fill;strokeScale=soundScale=0;}
        if(started && !single && synced<6 && !heard.continuation){
          synced++;
          if(!direct && synced<6)phases.anchorNext(synced%2?'out':'in');
        }else if(started && single) synced=Math.min(3,synced+1);
      }
      // In mouth mode the segmenter retains a confirmed low-level tail. Use
      // the same bounded floor for the envelope so duration and fill include
      // that tail instead of dropping to zero at the normal attack threshold.
      const envelopeFloor=direct&&mouth?Math.max(reading.off*.55,Math.min(reading.on,(reading.ambient||0)*1.33)):reading.off;
      const raw=Math.max(0,reading.level-envelopeFloor);
      const attack=Math.max(.00005,reading.on-reading.off);
      // A low-latency envelope moves ahead of the more conservative counter.
      // Compare only sustained sounds. A single loud click cannot set the scale.
      const current=Math.sqrt(unit(raw/Math.max(attack*1.35,reference||attack*5)));
      const moving=raw>0 && (heard.active || reading.level>=reading.on);
      level=ease(level,moving?current:0,dt,current>level?.038:.12);
      if(heard.active && raw>0){
        // Accumulate the sound envelope over time. Its integral is a personal
        // visual scale, never a conversion to litres. Keep the denominator
        // fixed for the duration of this stroke.
        const k=visual||(!direct||heard.directionKnown ? heard.sounding : null);
        if(!strokeScale)strokeScale=(k&&ranges[k])||Math.sqrt(Math.max(attack,reference||raw))*1.65;
        // A direction-independent estimate for sound and light. Keep the
        // reference fixed during this stroke, even if a label is corrected.
        if(!soundScale)soundScale=Math.sqrt(Math.max(attack,reference||attack*5))*1.65;
        const scale=strokeScale;
        air+=Math.sqrt(Math.min(raw,Math.max(attack*3,reference*2.6)))*(heard.confirmed?heard.duration:dt);
        const relative=unit(air/Math.max(.00001,scale));
        if(k)target=k==='out'?Math.max(atStart,visual?fill:0)*(1-relative):relative;
        activeTime+=dt;
        weight+=dt;
        energy+=raw*raw*dt;
        peak=Math.max(peak,raw);
      }
      if(heard.ended){
        // A confirmed exhale gives the best pause origin. An inhale-only or
        // single-channel segment remains explicitly estimated in the HUD and
        // history, so a quiet interval is never presented as lung volume.
        if(heard.label){
          lastSoundEnd=clock-(Number.isFinite(heard.sinceEnd)?heard.sinceEnd:0);
          quietBasis=heard.label==='out'&&!single&&(!direct||heard.endedKnown===true)?'exhale':single?'sound':'estimated';
        }
        if(weight>=.08 && peak>0){
          const rms=Math.sqrt(energy/weight);
          const soundPeak=Math.min(peak,2.4*rms);
          reference=Math.max(reference,reference ? Math.min(soundPeak,reference*2.6):soundPeak);
          prepared=true;
          if(started && ranges[heard.label]!=null&&(!direct||heard.endedKnown||single)) {
            const k=heard.label;
            if((k==='in'||k==='breath')&&!ribValid&&oldRoundState?.phase!=='recover'&&air>0){
              maxStrength=Math.max(maxStrength,air);
              if(set.strengths.length<150)set.strengths.push(air);
            }
            ranges[k]=Math.max(ranges[k],ranges[k]?Math.min(air,ranges[k]*2):air);
            if(k==='out')target=0;
          }
        }
        weight=energy=peak=0;
      }
      if(heard.active && activeTime>=.22 && !prepared && peak>0){
        prepared=true;reference=Math.min(peak,2.4*Math.sqrt(energy/Math.max(.0001,weight)));
      }
      // A hand or controller moving with the lower ribs gives an independent
      // excursion signal. Never add acoustic and rib counts for the same cycle.
      if(started && hadRibs!==ribValid){
        rounds.interrupt();lastSignal=lastCycle=null;direction=previousDirection='unknown';lastDirection=-Infinity;
        wasActive=false;quietSeconds=phaseTime=0;part=from=null;outStarted=false;phrase=null;
        oldRoundState=null;phase='listening';hadRibs=ribValid;
      }
      const ribDir=ribValid ? rib.phase==='expanding'?'in':rib.phase==='releasing'?'out':'unknown':'unknown';
      const micDir=!single && (!direct||heard.directionKnown) && ['in','out'].includes(heard.sounding) ? heard.sounding:'unknown';
      directionKnown=ribValid||!direct||heard.directionKnown===true;
      const active=ribValid ? ribDir!=='unknown'||(heard.active&&moving) : heard.active&&moving;
      if(ribValid){
        ribTime+=dt;
        fill=ease(fill,unit(rib.fill??rib.depth),dt,.075);
        direction=ribDir;
      } else {
        direction=micDir;
        // An uncertain direction must remain neutral. Using the raw level
        // here made the orb jump toward an arbitrary inhale/exhale side and
        // then snap during a quiet tail.
        const value=single ? level : direct&&heard.active&&!directionKnown&&!visual ? fill : target;
        fill=ease(fill,value,dt,value>fill?.065:.15);
      }
      if(active && direction!=='unknown'){previousDirection=direction;lastDirection=clock;}
      if(!active && clock-lastDirection>.35)direction='unknown';
      if(!started)return snapshot(active,heard.confirmed,'mic');
      const count=ribValid ? !!rib.onset : heard.count;
      if(count)outStarted=false;
      if((ribValid?ribDir==='out':single?heard.ended&&heard.label==='breath':heard.confirmed&&direction==='out')&&!outStarted){
        outStarted=true;drop=true;releaseAt=clock;
      }
      if(drop||count){
        phrase=drop?'out':'in';
        phraseStart=clock;phraseTail=tail;
      }
      if(count) {
        if(lastCycle!==null && clock-lastCycle<10 && quietSeconds<3 && oldRoundState?.phase!=='recover'){
          period=clock-lastCycle;
          if(period>.55){
            cycles.push(period);if(cycles.length>7)cycles.shift();
            if(set.periods.length<150)set.periods.push(period);
          }
        }
        else period=null;
        lastCycle=clock;
      }
      if(active){
        if(!wasActive && quietSeconds>=1.45){
          const gap=Math.max(0,quietSeconds-(ribValid?0:heard.duration-dt));
          prevGap=gap;
          if(oldRoundState?.phase==='recover'&&set.returnQuiet===null&&(part==='in'||single))set.returnQuiet=gap;
        }
        const d=direction==='unknown'?'breath':direction;
        if(!wasActive || d!==part){
          part=d;from=clock-(ribValid?0:heard.duration);
        }
        phaseTime=Math.max(0,clock-from);
        quietSeconds=0;
      }else if(wasActive && part && phaseTime>.1) {
        lastLength=Number.isFinite(heard.endedDuration)?heard.endedDuration:phaseTime;
        const list=lengths[part];list.push(lastLength);if(list.length>60)list.shift();
        const durations=part==='breath'?set.sounds:set[part];
        if(durations.length<150)durations.push(lastLength);
        if((part==='out'||single) && lastLength>.2 && lastLength<9) {
          tailTimes.push(lastLength);if(tailTimes.length>7)tailTimes.shift();
          tail=ease(tail,Math.max(.55,Math.min(3.8,median(tailTimes))),1,.95);
        }
      }
      wasActive=active;
      if(active||count){lastSignal=clock;ever=true;sessionStart=false;}
      // Only a second sensor can keep the upper state open indefinitely.
      // With the microphone alone a direction error must not suppress quiet.
      const upper=previousDirection==='in' && ribValid && fill>.58;
      const cue={count,sound:active||upper,onset:ribValid ? !!rib.onset : heard.confirmed};
      if(direct&&!ribValid&&!active&&Number.isFinite(lastSoundEnd))cue.soundEndAt=lastSoundEnd;
      if(uncertainTop && heard.confirmed && heard.label==='out' && !count)
        cue.pairedRelease=true;
      let snap=oldRoundState;
      if(!sessionStart && lastSignal!==null){
        // Classifying sustained sound takes time. Use its onset at the
        // boundary so detector latency cannot promote a short gap to a set.
        if(cue.onset&&!ribValid)cue.onsetAt=clock-heard.duration;
        snap=rounds.update(clock,cue);
        oldRoundState=snap;
        if(snap.counted)events++;
        if(snap.events.includes('hold-cancel'))quietCancels++;
        if(snap.events.includes('hold-end')){
          returnAt=clock;returns++;
          if(!single && !ribValid)phases.anchorNext('out');
          set.quiet=snap.lastHold;
          set.quietBasis=quietBasis;
          set.unpaired=gapAfterIn;
        }
        if(snap.phase==='recover'&&!direct&&!ribValid&&!single&&heard.confirmed&&heard.label==='out')
          phases.anchorNext('in');
        if(snap.events.includes('round-end')){
          if(series.length<100)series.push(setSummary(round,snap.holds.at(-1).breaths));
          set=empty();
          returnAt=-Infinity;
        }
        round=snap.round;
      }
      const gap=lastSignal==null?0:clock-lastSignal;
      const preciseGap=!active&&direct&&!ribValid&&snap?.phase==='hold'&&Number.isFinite(lastSoundEnd)
        ?Math.max(0,clock-lastSoundEnd):null;
      quietSeconds=preciseGap===null?gap:preciseGap;
      // 'Quiet' describes what the sensors report. A high, steady rib position
      // keeps the upper harmony until the tracked excursion starts to fall.
      if(lastSignal===null)phase='listening';
      else if(snap?.phase==='recover' && (single || active || clock-returnAt<2.1 ||
          upper || !outStarted))phase='return';
      else if(!active && gap>1.45) {
        phase=upper?'return':'quiet';
      } else phase='flow';
      const result=snapshot(active,!!(count||heard.confirmed),ribValid?'ribs':'mic');
      if(result.pause)quietMusicSeconds+=dt;
      return result;
    }
    function snapshot(active,onset,source) {
      const mode=phases.read().mode;
      const release=clock-releaseAt;
      const roundPhase=oldRoundState?.phase||'breathe';
      const returning=roundPhase==='recover'&&(single||!outStarted);
      const gapLabel=quietSeconds<.35?null:returning?'after return':single?'after sound':
        part==='out'?'after out':part==='in'?'after in':null;
      // Both clocks start at the end of the audible movement. A small display
      // debounce never changes the time origin or requires a breath quota.
      const pause=gapLabel==='after return'?'return':
        roundPhase!=='recover'&&(gapLabel==='after out'||gapLabel==='after sound')?'release':
        roundPhase!=='recover'&&source==='mic'&&gapLabel==='after in'?'quiet':null;
      const blend=pause?unit((quietSeconds-.40)/.91):0;
      return {phase,active,onset,drop,tail,gapLabel,phrase:phraseAt(phrase,clock-phraseStart,phraseTail),
        song:lakeSong(clock,returning),
        roundPhase,returning,pause,digitalQuiet,interference,settled:blend*blend*(3-2*blend),
        releaseQuiet:pause==='release'||pause==='quiet'?quietSeconds:set.quiet,
        returnQuiet:pause==='return'?quietSeconds:set.returnQuiet,
        release:release>=0&&release<8?release:null,
        level:unit(level),fill:unit(fill),direction:active?direction:'unknown',
        strokeOnset,strokeStrength:active&&soundScale?unit(air/soundScale):0,
        source,mode,round,count:oldRoundState?.breaths||0,total:events,prepared,hasInput,personal:!!profile,
        quietBasis,directionKnown,
        sync:Math.min(3,Math.floor(synced/(single?1:2))),single,period,cycle:median(cycles),quietSeconds,part,phaseTime,lastLength,
        progress:single?null:synced%2===1?'out':'in',priorPause:prevGap,
        lastSeen:lastSignal===null?null:clock-lastSignal,ever};
    }
    function summary() {
      const mean=a=>a.length?+(a.reduce((s,n)=>s+n,0)/a.length).toFixed(1):null;
      const current=setSummary(round,rounds.read().breaths);
      if(quietSeconds>=.35){
        if((part==='out'||single)&&current.quiet==null){current.quiet=roundTime(quietSeconds);current.quietBasis=quietBasis;}
        if(part==='in'&&!hadRibs&&oldRoundState?.phase==='hold'&&current.quiet==null){
          current.unpaired=true;current.quiet=roundTime(quietSeconds);current.quietBasis=quietBasis;
        }
        if((part==='in'||single)&&oldRoundState?.phase==='recover'&&current.returnQuiet==null)current.returnQuiet=roundTime(quietSeconds);
      }
      const sets=series.concat([current]).map(({strength,...row})=>({...row,
        signalPercent:strength===null||!maxStrength?null:Math.round(100*strength/maxStrength)}));
      return {soundsMatched:ever,breaths:events,rounds:round,directionMode:phases.read().mode,
        meanIn:mean(lengths.in),meanOut:mean(lengths.out),meanSound:mean(lengths.breath),
        lastQuiet:quietSeconds>=1.45?+quietSeconds.toFixed(1):prevGap===null?null:+prevGap.toFixed(1),
        falsePauses:quietCancels,losses,unavailableSeconds:+unavailable.toFixed(1),ribSeconds:+ribTime.toFixed(1),
        micStats:{speech:roundTime(voiceSeconds),soft:roundTime(weakSeconds),audible:roundTime(signalSeconds),
          quiet:roundTime(quietMusicSeconds),returns},sets};
    }
    return {start,update,interrupt,summary};
  }
  root.createLiveBreath=createLiveBreath;
  root.stillfieldLakeSong=lakeSong;
  root.liveBreathReference=reference;
  if(typeof module==='object'&&module.exports)module.exports={createLiveBreath,reference,phraseAt};
})(typeof window==='undefined'?globalThis:window);
