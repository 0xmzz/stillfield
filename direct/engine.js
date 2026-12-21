(function (root) {
  'use strict';

  /*
   * Small, DOM-free host for the direct Quest build. The native shell owns
   * permissions, menus and drawing. This module owns only the same local
   * microphone, breath, music and journal modules used by the browser build.
   */
  const Direct = root.Direct || {};
  const now = () => (root.performance && typeof root.performance.now === 'function')
    ? root.performance.now() : Date.now();
  const finite = (n, fallback = 0) => Number.isFinite(n) ? n : fallback;
  const clamp = (n, a = 0, b = 1) => Math.max(a, Math.min(b, finite(n)));
  let active = null;
  let journal = null;

  function call(name, ...args) {
    try { if (typeof Direct[name] === 'function') Direct[name](...args); } catch (_) {}
  }
  function status(kind, message) { call('status', String(kind), String(message || '')); }
  function runStatus(run, kind, message, force = false) {
    const text = String(message || '');
    const t = now();
    if (!force && run.lastStatusKind === kind && run.lastStatus === text && t - run.lastStatusAt < 500) return;
    run.lastStatusKind = kind; run.lastStatus = text; run.lastStatusAt = t;
    status(kind, text);
  }
  function frame(payload) { call('frame', JSON.stringify(payload)); }
  function textFor(b) {
    if (b?.preview) return [b.returning?'Deep Waves   ·   Return':'Deep Waves   ·   Serene', 'Pinch to close · No microphone'];
    if (b?.checkLines) return b.checkLines;
    if (b?.phase === 'unavailable') return ['Microphone paused', 'Waiting for input · No time counted'];
    if (!b?.ever) return [b?.interference ? 'Filtering speech' : 'Breathe naturally',
      (b?.silent ? 'Sound off · ' : '') + 'Start at your own pace   ·   No timing to match'];
    try {
      // The first pairs train in the background. Keep the actual count on
      // screen without implying a three-breath requirement.
      const readout={...b,sync:3};
      if(!b.directionKnown)readout.direction='unknown';
      if(b.quietBasis!=='exhale' && b.pause==='release')readout.pause='quiet';
      const lines = typeof root.breathReadout === 'function' ? root.breathReadout(readout) : [];
      if(b.active&&!b.single&&!b.directionKnown&&!b.returning)
        lines[0]='Breath   '+finite(b.phaseTime).toFixed(1)+' s';
      if(!b.active&&!b.returning&&b.ever&&b.roundPhase!=='recover'&&b.quietSeconds<SERENE_AT)
        lines[0]=b.quietSeconds<1.6?'Breathing':'Settling   0:0'+Math.floor(b.quietSeconds);
      if((b.active||b.teach)&&!b.returning&&!b.single&&!b.interference&&b.evidence){
        const info='Set '+b.round+'   ·   ~'+b.count+(b.count===1?' breath':' breaths');
        const source=b.evidence==='manual'?'Your mark':
          b.evidence==='pair'?'Matched your sound · estimate':
          b.evidence==='profile'?'Tuned mic · estimate':
          b.teach?'Optional · Mark one inhale and one exhale':'Listening';
        lines[1]=info+'   ·   '+source;
      }
      return [String(lines?.[0] || ''), String(lines?.[1] || '')];
    } catch (_) { return ['', '']; }
  }
  function preferences(input) {
    input = input || {};
    return {
      live: true, direct: true, nightfall: true, mode: 'breathe', hands: false, duration: 0, kind: 'xr', side: null,
      sound: input.sound !== false, headphones: input.headphones === true,
      heart: input.heart === true && !input.calibrating,
      handsFree: input.handsFree === true && !input.calibrating,
      hear: input.hear === 'single' ? 'single' : 'both',
      reverseDirections: input.reverseDirections===true && input.hear!=='single',
      mouth: input.mouth!==false, guide: input.guide===true&&!input.calibrating,
      usbCheck: input.usbCheck===true && input.calibrating===true,
      score:'waves', binaural: input.headphones===true,
      calibrating: input.calibrating === true,
      campfire: input.campfire === true
    };
  }
  function finishRecord(run, result, checkpoint=false) {
    if (!run.recordId || !run.journal) return;
    try {
      const save=checkpoint?run.journal.checkpoint:run.journal.finish;
      const saved = save(run.recordId, {
        status: result.status || 'stopped', stage: result.stage || 'breathe',
        elapsed: Math.round(finite(result.elapsed, 0) * 10) / 10,
        timing: { breath: run.breath?.summary ? run.breath.summary() : null,
          music:{...run.playback,score:'waves'}, ...(run.pulse ? {heart:run.pulse.summary()} : {}),
          ...(run.campStats?.size ? {camp:Array.from(run.campStats.values(),s=>Object.fromEntries(
            Object.entries(s).map(([k,v])=>[k,Math.round(v*100)/100])))} : {}) }
      });
      run.unsaved = saved === false || run.journal.storageAvailable?.()===false;
      if(!run.unsaved&&run.pulse?.trace)root.StillfieldReports?.save(run.recordId,run.pulse.trace());
    } catch (_) { run.unsaved = true; }
    if(!checkpoint)run.recordId = null;
  }
  function closeQuietly(resource) {
    try { resource?.close?.(); } catch (_) {}
  }
  function closeAudio(run) {
    if (run.cue) call('passage', 0);
    try { run.music?.stop?.(); run.music?.dispose?.(); } catch (_) {}
    try {
      if (run.audio && run.audio.state !== 'closed') {
        const p = run.audio.close(); if (p?.catch) p.catch(() => {});
      }
    } catch (_) {}
    run.music = null; run.audio = null;
  }
  function micOptions(options) {
    // Tap models already use the user's direction labels. Applying the
    // manual flip again would undo them. Freeze this choice for the run.
    const learned = root.StillfieldTaps?.read(options);
    const profile = learned || root.StillfieldCheck?.read?.(options) || null;
    return { ...options, profile, reverseDirections:learned?false:options.reverseDirections,
      spectrum: !!options.mouth || !!options.calibrating || profile?.feature === 'dual' };
  }
  function startAudio(run) {
    if (run.options.campfire || !run.options.sound || run.options.calibrating || run.music ||
        (typeof Direct.passage==='function' && !run.fallback) || typeof root.createLiveBreathAudio !== 'function') return;
    const Ctor = root.AudioContext || root.webkitAudioContext;
    if (typeof Ctor !== 'function') throw new Error('Audio is unavailable on this headset.');
    run.audio = new Ctor({ latencyHint: 'interactive' });
    run.music = root.createLiveBreathAudio(run.audio, {...run.options, destination:run.audio.destination});
    const p = run.audio.resume?.(); if (p?.catch) p.catch(() => {});
  }
  const SERENE_AT=5, RETURN_AT=1.25, RETURN_FADE=13.5;
  const smooth=x=>{x=clamp(x);return x*x*(3-2*x);};
  // Keep the cadence of confirmed *sounds*, even if neither direction
  // can be identified. A split tail isn't a new sound. The median resists
  // one stray onset and the running age eases down during a long stroke.
  function response(run,b,t,dt){
    if(!run.response || !b.ever || b.interference || b.phase==='unavailable' ||
       run.calibration || b.preview || t-run.response.at>.4 || t<run.response.at){
      run.response={at:t,on:null,intervals:[],period:1.55,armed:false,canRest:false,
        energy:0,depth:0,rate:0,started:null};
    }
    const r=run.response;
    r.at=t;
    const live=b.ever&&!b.interference&&b.phase!=='unavailable'&&!b.preview&&!run.calibration;
    const moving=live&&b.active&&!b.digitalQuiet;
    if(moving&&b.strokeOnset){
      if(r.armed){
        r.started=t;
        r.intervals.length=0;
        r.period=1.55;
      }else if(r.on!=null){
        const interval=(t-r.on)/(b.single?2:1);
        if(interval>=.26&&interval<=5){
          const a=r.intervals;
          a.push(interval);
          if(a.length>3)a.shift();
          const sorted=a.slice().sort((x,y)=>x-y);
          const median=sorted.length===2?(sorted[0]+sorted[1])*.5:sorted[sorted.length>>1];
          r.period=.75*median+.25*interval;
        }
      }
      r.on=t;
      r.armed=false;
      r.canRest=true;
    }
    if(live&&!moving&&r.canRest&&b.quietSeconds>=1.8)r.armed=true;
    const age=r.on==null?0:(t-r.on)/(b.single?2:1);
    const period=Math.max(r.period,age-.18);
    const speed=smooth((2.75-period)/2.25);
    const relax=(from,to,tau)=>from+(to-from)*(-Math.expm1(-dt/tau));
    r.rate=relax(r.rate,r.on==null||r.armed?0:speed,.25);
    r.energy=relax(r.energy,moving?.12+.88*clamp(b.level):0,moving?.049:.14);
    r.depth=relax(r.depth,moving?clamp(b.strokeStrength):0,moving?.084:.26);
    const ageSinceStart=r.started==null?0:t-r.started;
    const bloom=smooth(ageSinceStart/.26)*(1-smooth((ageSinceStart-.26)/1.32));
    return {breathEnergy:r.energy,breathRate:r.rate,breathDepth:r.depth,breathBloom:bloom,
      liveTone:!!(live&&run.options.sound&&!run.fallback)};
  }
  // Direction is taken after tap correction. The symmetric response does
  // not depend on direction, the optional bar, or any pacing clock.
  function worldSignals(run,b,display,elapsed){
    if(!run.world)run.world={open:.38,flow:0,pulse:0,last:finite(elapsed)};
    const w=run.world;
    const t=finite(elapsed),dt=Math.max(0,Math.min(.25,t-w.last));
    w.last=t;
    const motion=response(run,b,t,dt);
    const valid=!b.preview&&!run.calibration&&b.ever&&b.phase!=='unavailable'&&
      !b.interference&&!b.digitalQuiet;
    const active=valid&&b.active;
    const direction=display?.directionKnown&&
      (display.direction==='in'||display.direction==='out')?display.direction:'unknown';
    const fill=clamp(display.fill);
    const openTarget=active ?
      (direction==='in'?.38+.56*fill:direction==='out'?.38+.14*fill:.38+.20*fill) : .38;
    const flowTarget=active ? (direction==='in'?1:direction==='out'?-1:0) : 0;
    // A small symmetric pulse remains possible when direction is uncertain.
    // It stops with the accepted sound and cannot grow with hold duration.
    const pulseTarget=active?.08+.42*clamp(b.level):0;
    const follow=(from,to,rate)=>from+(to-from)*(1-Math.exp(-dt*rate));
    w.open=clamp(follow(w.open,openTarget,3.8));
    w.flow=Math.max(-1,Math.min(1,follow(w.flow,flowTarget,4.4)));
    w.pulse=clamp(follow(w.pulse,pulseTarget,7.2));
    return {worldOpen:w.open,worldFlow:w.flow,worldPulse:w.pulse,...motion};
  }
  // Use the detected sound end as the original clock. Delay the presentation
  // independently. The final wash fades by ~15s, without forcing a reset.
  function score(run,b,elapsed) {
    const ok = b.phase !== 'unavailable' && !run.calibration && !b.previewFade;
    const gap=finite(b.quietSeconds);
    const recovering=b.roundPhase==='recover';
    const quiet=ok && b.ever && !b.active && !recovering && b.campStage!=='rest';
    // Let speech pass without launching new audio. An existing wave can
    // continue through a voice, but never through hardware input loss.
    if(b.interference)run.lastVoice=elapsed;
    const clear=elapsed-(run.lastVoice??-Infinity)>.5;
    const serene=quiet && gap>=SERENE_AT && (clear||run.cue===1);
    let cue=0;
    if(ok && b.preview)cue=b.returning?2:1;
    else if(ok && b.returning && b.ever){
      // Bridge the inhale with the existing wave. Change its character
      // only once the returning breath has actually gone quiet.
      if(!b.active && gap>=RETURN_FADE)cue=0;
      else if(!b.active && gap>=RETURN_AT && (clear||run.cue===2))cue=2;
      else if(run.cue===1)cue=1;
    }else if(serene)cue=1;
    b.serene = run.options.campfire && b.campStage ?
      ok && b.campStage==='serene' : cue===1 && !b.returning;
    if (run.options.campfire) cue = 0;
    b.cue=cue;
    if(!b.returning)run.returnStart=null;
    else if(run.returnStart==null)run.returnStart=elapsed;
    const arrival=b.returning?smooth((elapsed-run.returnStart)/3.2):0;
    b.arrival=arrival*(b.preview?1:1-smooth((gap-11.5)/4));
    if(!b.preview && !run.calibration){
      b.settled=b.returning?1-arrival:quiet?smooth((gap-1.6)/5.5):0;
      if(b.serene){b.pause=b.pause||'quiet';b.releaseQuiet=gap;}
    }
    const change = (run.cue||0)!==cue;
    if(run.options.sound&&cue)run.guardedUntil=elapsed+1.75;
    if (change) {
      run.cue=cue;run.atCue=elapsed;run.nextCheck=0;
    }
    if (run.options.campfire) { b.output = ''; return; }
    if (!run.options.sound) { b.silent = true; b.output = 'Sound off'; return; }
    if (change) {
      if(cue===1)run.playback.serene++;
      if(cue===2)run.playback.returns++;
    }
    if (change || (cue && elapsed>=run.nextCheck)) {
      run.nextCheck=elapsed+.15;
      let ack=-1;
      if (!run.fallback && typeof Direct.passage==='function') {
        try { ack=Direct.passage(cue); } catch (_) {}
      }
      if (cue && (ack===-1 || (ack===0 && elapsed-run.atCue>1.3))) {
        if (!run.fallback) {
          call('passage',0);run.playback.backup++;
          run.fallback=true;
          try{startAudio(run);}catch(_){closeAudio(run);}
        }
        ack=-1;
      }
      if (ack>0)run.playback[cue===1?'serenePlayed':'returnPlayed']=true;
      if (ack===-2)run.playback.muted=true;
      run.output=ack;
    }
    if(cue) b.output=run.output===-2?'Media muted':run.output===cue?'Deep Waves':
      run.fallback?(run.audio?.state==='running'?'Waves · Backup':'Audio paused'):'Fading in';
  }
  function playbackStats(){return {serene:0,returns:0,serenePlayed:false,returnPlayed:false,backup:0,muted:false};}
  // Only numeric fields cross from the selected GATT link. Map notification
  // arrival to the page's monotonic clock, including Android and WebView delay.
  function heart(bpm, received) {
    const run=active;
    if (!run?.pulse || run.closed || !Number.isFinite(received)) return;
    const delay = Number(Direct.heartClock()) - received;
    if (!Number.isFinite(delay) || delay < 0 || delay > 2000) return;
    // BLE notifications can arrive between audio ticks. Commit them once
    // the phase timeline includes that instant, preserving arrival order.
    if (run.readings.length<16) run.readings.push({at:now()-delay,bpm});
  }
  function emit(run, b, elapsed, reading) {
    if (!b) return;
    score(run,b,elapsed);
    // Campfire is an exploration overlay: sets still advance, but skipped
    // films must not be replayed when Deep Waves is restored.
    if(run.options.campfire && b.serene && Number.isFinite(b.round) && b.round>(run.filmRound||0))
      run.filmRound=b.round;
    // Cue 1 continues under the return inhale. Only a genuine Serene entry
    // advances the reel. Keep the serial on subsequent frames so the ~10 Hz
    // Android UI cannot miss an entry between paints or replay the same set.
    if(b.cue===1 && b.ever && !b.active && !b.returning && !b.interference &&
       !b.preview && !run.calibration && b.phase!=='unavailable' && b.round>(run.filmRound||0)){
      run.filmRound=b.round;
      run.filmSerial=(run.filmSerial||0)+1;
    }
    let pulse;
    // The detector owns the boundaries. The same snapshot reaches the mixer,
    // fire, tracker and band log even when the 10 Hz bitmap misses a stroke.
    const campStage=run.options.campfire ? b.campStage || 'breathing' : null;
    const pulseNow=now();
    if (run.pulse) {
      const t = pulseNow;
      const phase = !b.ever || b.phase==='unavailable' ? '' :
        campStage ? (campStage==='hold'?'return':campStage) :
        b.returning ? 'return' : b.serene ? 'serene' : 'breathing';
      const finalHold=campStage ? campStage==='hold' :
        phase==='return'&&!b.active&&b.quietSeconds>=.35&&!b.interference;
      run.pulse.frame(t,b.round,phase,finalHold);
      for (const reading of run.readings) run.pulse.sample(reading.at,reading.bpm);
      run.readings.length=0;
      pulse=run.pulse.live(t,!!campStage);
    }
    const taps=run.taps?.view(elapsed,b,elapsed<(run.guardedUntil||0));
    const follow=run.follower?.update(elapsed,b,taps);
    const display=follow?{...b,fill:follow.fill,direction:follow.direction,
      directionKnown:follow.direction!=='unknown',evidence:follow.evidence,
      teach:!run.options.campfire&&!!taps?.canCorrect&&run.options.mouth&&!taps.paired&&!b.personal&&elapsed<25}:b;
    const lines = textFor(display);
    if(b.returning&&!b.active&&b.quietSeconds>=.35&&!b.preview)
      lines[0]=lines[0].replace(/^After return/,'Final hold');
    if(b.preview)lines[1]=b.previewFade?'Preview complete':b.output+'   ·   Pinch to close';
    else if((b.cue || (run.options.campfire && b.serene)) && b.ever){
      if(b.serene){
        const whole=Math.floor(b.quietSeconds);
        lines[0]='Serene   '+Math.floor(whole/60)+':'+String(whole%60).padStart(2,'0');
        if(b.quietBasis!=='exhale')lines[0]+='   ·   Estimated';
      }
      lines[1]='Set '+b.round+'   ·   ~'+b.count+(b.count===1?' breath':' breaths')+(b.output?'   ·   '+b.output:'');
    }
    // The direction guess must not coach the wearer during the blind check.
    if(run.calibration){
      frame({fill:.45,level:clamp(b.level),still:.24,worldOpen:.38,worldFlow:0,worldPulse:0,
        elapsed,top:lines[0],sub:lines[1]});
      return;
    }
    let pace=run.options.guide?follow?.pace:undefined;
    if(campStage && pace){
      // A brief, non-prescriptive sound meter is part of the tracker.
      // Recede as the user's own rhythm takes over, never pace the pauses.
      const strength=1-smooth((finite(b.count)-1)/4);
      pace=campStage==='breathing' && strength>.025 && b.ever && !b.interference
        ? {...pace,opacity:strength*.88} : null;
    }
    const world=worldSignals(run,b,display,elapsed);
    // Reuse phase-gated chart data locally. Never include a pulse in the USB trace.
    const fireReading=run.options.campfire && reading ? {...reading,heart:pulse,now:pulseNow} : reading;
    const campfireFrame=run.options.campfire&&run.fire
      ? {...run.fire.update(elapsed,b,display,fireReading),campfire:true,liveTone:false} : null;
    if(campfireFrame){
      campfireFrame.campPhase=campStage;
      campfireFrame.guideBlocked=!!(b.interference||b.digitalQuiet||b.phase==='unavailable');
      campfireFrame.guideActive=!!(b.active&&!campfireFrame.guideBlocked);
      campfireFrame.guideStrength=campfireFrame.guideActive?clamp(finite(b.strokeStrength)):0;
      campfireFrame.campEstimated=!!b.campEstimated;
      campfireFrame.campSeconds=campStage==='breathing'?elapsed:Math.max(0,finite(b.campSeconds));
    }
    // Keep only per-set aggregates for later review. Never persist raw audio.
    if(campfireFrame && b.ever && Number.isInteger(b.round) && b.round>0 && b.round<=100){
      const dt=Math.max(0,Math.min(.25,elapsed-(run.campAt??elapsed)));
      run.campAt=elapsed;
      const stats=run.campStats??=new Map();
      if(!stats.has(b.round))stats.set(b.round,{round:b.round,outSeconds:0,hotSeconds:0,
        uncertainSeconds:0,peakWind:0,peakFade:0,returns:0});
      const s=stats.get(b.round), f=campfireFrame;
      if(f.fireWind>.27)s.outSeconds+=dt;
      if(f.fireWind>.60)s.hotSeconds+=dt;
      if(b.active && root.StillfieldFire.directionFor(b,display)==='unknown')s.uncertainSeconds+=dt;
      s.peakWind=Math.max(s.peakWind,f.fireWind);
      s.peakFade=Math.max(s.peakFade,f.fireFade||0);
      if(b.returning&&!run.campReturned)s.returns++;
      run.campReturned=!!b.returning;
    }else run.campAt=null;
    if(campStage==='rest' && run.recordId && run.journal?.checkpoint && run.savedRound!==b.round){
      finishRecord(run,{elapsed,stage:'rest'},true);
      // Retry at the next set or session end, never on every render frame.
      run.savedRound=b.round;
    }
    if(campfireFrame && run.watch){
      // Only calibrated scalar levels, state and effect targets. No spectrum,
      // voice samples, session identifiers, pulse or user-entered text.
      const block=!reading || b.phase==='unavailable' || reading.status==='unavailable'?'missing':
        (b.interference || reading.interference)?'speech':(b.digitalQuiet || reading.digitalQuiet)?'zeros':'';
      const q=x=>Math.round(finite(x)*10000)/10000;
      const f=campfireFrame;
      f.trace=[finite(reading?.level),finite(reading?.on),finite(reading?.off),block,!!b.active,!!b.strokeOnset,
        root.StillfieldFire.directionFor(b,display),display.evidence||'signal',q(b.quietSeconds),
        finite(b.round),finite(b.count),b.roundPhase||'breathe',!!b.returning,
        q(f.fireWind),q(f.fireHeat),q(f.fireCatch),q(f.fireBed),q(f.fireQuiet),q(f.fireReturn),q(f.fireGrowth)];
    }
    frame({ pace,targets:!!run.taps,canCorrect:!!taps?.canCorrect,corrected:taps?.corrected,tapNote:taps?.tapNote,
      fill:clamp(display.fill)*(b.returning?1:1-clamp(b.settled)), level:clamp(b.level), still:clamp(b.settled),
      returning:b.arrival, warm:b.returning?b.arrival:display.directionKnown&&display.direction==='out'?.6:0,
      lift: display.direction==='in' ? clamp(b.phrase?.bloom) : 0,
      drop: display.direction==='out' ? clamp(b.phrase?.bloom) : 0,
      pan:.55*Math.sin(elapsed*.27)+.2*Math.sin(elapsed*.13),
      ...world,
      ...(campfireFrame || {}),
      cue:b.cue, filmSerial:run.filmSerial||0, heard:!!b.ever, pulse, output:b.output||'', top: lines[0], sub: lines[1], phase: b.phase || 'listening',
      elapsed: finite(elapsed), count: finite(b.count), round: finite(b.round),
      phaseTime: finite(b.phaseTime), quietSeconds: finite(b.quietSeconds) });
  }
  function stopRun(run, statusKind = 'ended', statusMessage = 'Session ended.') {
    if (!run || run.closed) return;
    run.closed = true;
    if (run.timer) { clearInterval(run.timer); run.timer = null; }
    try { run.abort?.abort(); } catch (_) {}
    closeQuietly(run.mic);
    closeAudio(run);
    let calibrationMessage = '';
    if (run.calibration) {
      try { run.calibration.cancel?.(); } catch (_) {}
      const report = run.calibration.report?.();
      if (report) {
        if(report.saved){
          if(report.mouth)root.StillfieldTaps?.reset(run.options);
          call('calibrated');
        }
        if(report.detail){
          const {mouth,saved,candidate,interrupted,micCount,priorCount,detail}=report;
          const {hits,opposite,prior,priorOpposite,acoustic,reason,inCoverage,outCoverage}=detail;
          call('checkReport',JSON.stringify({mouth,saved,candidate,interrupted,micCount,priorCount,
            detail:{hits,opposite,prior,priorOpposite,acoustic,reason,inCoverage,outCoverage}}));
        }
        const agreement = (a,b) => Math.round(50*(a+b))+'%';
        calibrationMessage = report.interrupted ? 'Check interrupted · Tuning unchanged' :
          !report.enough ? 'Too little clear sound · Tuning unchanged' :
          report.mouth?(report.saved?'Mouth profile saved':'Mouth check · Previous settings kept'):
          (report.saved ? 'Tuned' : 'Unchanged') + ' · Cue match   Nose ' +
          agreement(report.noseIn,report.noseOut) + '   Mouth ' + agreement(report.mouthIn,report.mouthOut);
      }
    }
    const summary = run.breath?.summary?.();
    const recordStatus = statusKind === 'error' || run.interrupted ? 'interrupted' : summary?.soundsMatched ? 'complete' : 'stopped';
    const savedSession=!!run.recordId && recordStatus==='complete' && !run.calibration && !run.preview;
    finishRecord(run, {status: recordStatus, stage: run.stage, elapsed: run.elapsed});
    if(savedSession&&!run.unsaved)call('sessionSaved');
    if (active === run) active = null;
    if (run.unsaved && statusKind !== 'error') statusMessage = 'Session ended · Could not save on this headset';
    else if (!run.calibration && summary && recordStatus === 'complete')
      statusMessage = 'Saved   ·   ~' + summary.breaths + (summary.breaths === 1 ? ' breath' : ' breaths') +
        '   ·   ' + summary.rounds + (summary.rounds === 1 ? ' set' : ' sets') + '   ·   Hold for history';
    status(statusKind, calibrationMessage || statusMessage);
  }
  // A quiet stream is healthy. Only replace a dead input or a persistently
  // suspended audio context. Never try to reopen a muted stream to bypass a mute.
  async function reconnect(run,t) {
    if(run.reopening || t<run.nextRetry)return;
    if(run.retries>=3){
      stopRun(run,'error','Mic unavailable · Pinch to retry');return;
    }
    run.reopening=true;
    run.retries++;
    closeQuietly(run.mic);run.mic=null;
    let mic;
    try {
      mic=await run.openMic(run.capture,run.abort.signal);
      setMicGuard(run,mic,run.elapsed);
      if(active!==run || run.closed || mic?.status?.()!=='ready')return;
      run.mic=mic;mic=null;
      run.lastGood=now();
    } catch (_) {
      // The next foreground tick retries after the backoff.
    } finally {
      closeQuietly(mic);
      run.nextRetry=now()+500*run.retries;
      run.reopening=false;
    }
  }
  function setMicGuard(run,mic,elapsed){
    const fire=!!((run.options.campfire&&run.options.sound||elapsed<(run.fireTail||0))&&
      !run.options.headphones&&!run.options.calibrating);
    mic?.setPlayback?.(fire||elapsed<(run.guardedUntil||0),fire);
  }
  function tick(run) {
    if (!active || active !== run || run.closed) return;
    const t = now();
    const elapsed = Math.max(0, (t - run.startedAt) / 1000);
    run.elapsed = elapsed;
    let reading;
    try {
      setMicGuard(run,run.mic,elapsed);
      reading = run.mic?.frame(t);
    } catch (_) { reading = null; }
    const policyMuted = typeof Direct.micSilenced === 'function' && Direct.micSilenced();
    if (policyMuted && reading?.reason!=='ended') {
      if(run.policySince==null)run.policySince=t;
      // Ignore brief routing changes on headset wake. A real policy mute
      // cancels the gap even when WebView still reports an enabled track.
      if(t-run.policySince<145)return;
      reading={status:'unavailable',reason:'policy'};
    } else run.policySince=null;
    const good = !!reading && run.mic?.status?.() === 'ready' && reading.status !== 'unavailable';
    if (!good) {
      run.taps?.clear();run.tap=null;
      // Silence with a live track is a valid observation. A suspended, muted or
      // ended track is missing data, and must never start or extend either gap.
      if(run.calibration){
        run.calibration.interrupt();
        stopRun(run,'error','Mic check interrupted · Tuning unchanged');
        return;
      }
      const b = run.breath.update(elapsed, null, null);
      b.phase = 'unavailable';
      run.music?.update({elapsed, breath:b});
      if (run.options.handsFree) {
        const lost=!reading || reading.reason==='ended';
        const suspended=reading?.reason==='suspended';
        if(suspended && !policyMuted && t-run.lastGood>400 && !run.triedResume){
          run.triedResume=true;
          try{run.mic?.resume?.()?.catch?.(()=>{});}catch(_){}
        }
        if(!policyMuted && (lost || (suspended && t-run.lastGood>3500)))reconnect(run,t);
      } else if (reading?.reason === 'ended' || (!policyMuted && t - run.lastGood > 8000 && !run.policyPaused)) {
        stopRun(run, 'error', 'Mic disconnected · Check microphone access and pinch to retry'); return;
      }
      run.policyPaused=policyMuted;
      emit(run, b, elapsed, reading);
      return;
    }
    run.policyPaused=false;run.triedResume=false;run.retries=0;
    run.lastGood = t;
    let b;
    try {
      if (run.calibration) {
        b = run.calibration.step(elapsed, reading, null, run.breath);
        if(run.options.usbCheck && b.checkSample && t>=(run.nextSample||0)){
          run.nextSample=t+125;
          const {elapsed,stage,route,expected,detected,baseline,strength}=b.checkSample;
          call('checkSample',JSON.stringify({elapsed,stage,route,expected,detected,baseline,strength}));
        }
        if (run.calibration.report?.()) {
          emit(run, b, elapsed, reading); stopRun(run, 'ended', 'Mic check complete.'); return;
        }
      } else {
        const tap=run.tap;run.tap=null;
        if(tap&&elapsed-tap.at<=.14&&!reading.interference)
          reading={...reading,tapStart:tap.label};
        b = run.breath.update(elapsed, reading, null);
      }
    } catch (error) { stopRun(run, 'error', error?.message || 'Breath tracking stopped.'); return; }
    b.silent = !run.options.sound;
    // Opening the lake or pairing a band isn't a session. Store nothing
    // until the first accepted breath, even if the room stays quiet for ages.
    if(run.options.handsFree && b.ever && run.journal && !run.recordAttempted){
      run.recordAttempted=true;
      try {run.recordId=run.journal.start(run.options);} catch (_) {run.unsaved=true;}
    }
    emit(run, b, elapsed, reading);
    if (!run.calibration || run.calibration.readyForMusic()) run.music?.update({elapsed, breath: b}, .016);
    if (run.calibration) runStatus(run, 'active', b.checkLines?.join(' · ') || 'Checking microphone.');
    else runStatus(run, 'active', b.pause === 'return' ? 'After return.' : b.pause ? 'Still water.' : 'Breath tracking active.');
  }
  async function start(input) {
    if (active) return false;
    const options = preferences(input);
    const run = {options, playback:playbackStats(), world:{open:.38,flow:0,pulse:0,last:0}, fire:root.StillfieldFire?.create?.(), closed: false, startedAt: now(), elapsed: 0, lastGood: now(), abort: new AbortController(), mic: null, breath: null, calibration: null, music: null, audio: null, journal: null, recordId: null, stage: 'breathe'};
    active = run; status('starting', 'Starting Stillfield and checking the microphone.');
    try {
      const openMic = root.openStillfieldMic || root.StillfieldBreathInput?.open;
      if (typeof openMic !== 'function') throw new Error('Breath microphone module is unavailable.');
      run.openMic=openMic;run.retries=0;run.nextRetry=0;
      const capture=run.capture=micOptions(options);
      run.mic = await openMic(capture, run.abort.signal);
      setMicGuard(run,run.mic,0);
      if (active !== run || run.closed) { closeQuietly(run.mic); return false; }
      if (run.mic.status?.() !== 'ready') throw new Error(run.mic.status?.() === 'noisy' ?
        'Room too loud · Pinch to check again' : 'Mic unavailable · Check access and pinch to retry');
      if(options.handsFree&&options.hear==='both'&&root.StillfieldTaps)
        run.taps=root.StillfieldTaps.create(options,capture);
      run.breath = root.createLiveBreath({...capture,onStroke:run.taps?
        (t,r,h,phase,afterSpeech)=>run.taps.observe(t,r,h,phase,afterSpeech,t<(run.guardedUntil||0)):null});
      if(!options.calibrating)run.follower=root.StillfieldPace?.create();
      if (!options.calibrating && typeof root.createResetJournal === 'function')
        run.journal = journal || (journal = root.createResetJournal());
      run.breath.start(run.journal ? root.liveBreathReference?.(run.journal.history(), options) : null);
      if (options.heart) {
        run.readings=[];
      }
      startAudio(run);
      if (options.campfire) { run.fire?.toggle(true); try { Direct.passage?.(0); } catch (_) {} }
      if (options.calibrating) run.calibration = root.StillfieldCheckSession.create(capture);
      else if (run.journal && !options.handsFree) run.recordId = run.journal.start(options);
      run.startedAt = now(); run.lastGood = run.startedAt;
      if(options.heart)run.pulse=root.StillfieldPulse?.create(run.startedAt);
      run.timer = setInterval(() => {
        try { tick(run); }
        catch (_) { stopRun(run, 'error', 'Audio engine interrupted · Pinch to restart'); }
      }, 16);
      status('active', options.calibrating ? 'Mic check is ready.' : 'Breath tracking active.');
      return true;
    } catch (error) {
      stopRun(run, 'error', error?.message || 'Could not start Stillfield.'); return false;
    }
  }
  function localDate(record,deviceClock) {
    return record.startedAt ? new Date(record.startedAt).toLocaleString('en-GB',
      {day:'numeric', month:'short', hour:'2-digit', minute:'2-digit', timeZone:deviceClock?undefined:'Asia/Dubai'}) : '';
  }
  function heartHistory(deviceClock=false) {
    const rows=[];
    try {
      const list=(journal || (journal=root.createResetJournal?.()))?.history?.() || [];
      for (const record of list) {
        const hr=record.result?.timing?.heart;
        if (record.options?.mode!=='breathe' || !hr?.sets?.length) continue;
        for (const set of [...hr.sets].reverse()) {
          rows.push({time:localDate(record,deviceClock), paused:record.status==='interrupted',
            baseline:hr.baseline, ...set});
          if (rows.length===5) break;
        }
        if (rows.length===5) break;
      }
    } catch (_) {}
    call('heartRows',JSON.stringify(rows));return rows;
  }
  function history(deviceClock=false) {
    const rows = [];
    try {
      const list = (journal || (journal = root.createResetJournal?.()))?.history?.() || [];
      for (const record of list) {
        if (record.options?.mode !== 'breathe') continue;
        const b = record.result?.timing?.breath;
        if (!b) continue;
        const time = localDate(record, deviceClock);
        const seconds = value => Number.isFinite(value) ? value.toFixed(1) + 's' : '–';
        for (const set of [...(b.sets || [])].reverse()) {
          if (!set.breaths && set.quiet == null && set.returnQuiet == null) continue;
          const label = set.estimated ? 'Estimated' : set.completed ? 'Done' :
            record.status === 'interrupted' ? 'Paused' : 'Set';
          const approx=set.quiet!=null && (set.quietBasis ? set.quietBasis!=='exhale' : set.unpaired);
          rows.push(`${time}   ·   ${label} ${set.round}   ·   ~${set.breaths}   ·   ${approx?'~':''}${seconds(set.quiet)}   /   ${seconds(set.returnQuiet)}`);
          if (rows.length >= 5) break;
        }
        if (rows.length >= 5) break;
      }
    } catch (_) {}
    call('history', JSON.stringify(rows)); return rows;
  }
  function preview(options = {}) {
    if (active) return false;
    const Ctor = root.AudioContext || root.webkitAudioContext;
    if (typeof Ctor !== 'function' || typeof root.createLiveBreathAudio !== 'function') { status('error', 'Audio preview is unavailable.'); return false; }
    const run = {options:preferences({...options,sound:true}),playback:playbackStats(),closed:false,timer:null,audio:null,music:null}; active = run;
    try {
      startAudio(run);
      const started = now(); status('starting', 'Previewing Deep Waves');
      run.timer = setInterval(() => {
        const elapsed = (now() - started) / 1000;
        if (elapsed >= 30) { stopRun(run, 'ended', 'Preview complete.'); return; }
        const returning = elapsed >= 15;
        const b = {preview: true, phase: returning ? 'return' : 'quiet', active: false, returning, pause: returning ? 'return' : 'release', settled:smooth(elapsed/4)*(1-smooth((elapsed-15)/3.2)), fill:.94*smooth((elapsed-15)/3.2), level:0, quietSeconds:elapsed, round:1, count:0};
        b.previewFade=elapsed>=28.3;
        emit(run, b, elapsed); run.music?.update({elapsed, breath: b}, .032);
      }, 32);
      return true;
    } catch (error) { stopRun(run, 'error', error?.message || 'Audio preview failed.'); return false; }
  }
  function pause() {
    if (active) { active.interrupted = true; stopRun(active, 'ended', 'Session interrupted · Pinch to start again'); }
  }
  function guide(enabled){
    if(active?.breath&&!active.calibration)
      active.options.guide=!!enabled;
  }
  function campfire(enabled){
    const run=active;
    if(!run||run.closed||run.calibration)return false;
    const value=enabled===true;
    if(run.options.campfire===value)return true;
    if(!value&&run.options.sound)run.fireTail=run.elapsed+.35;
    run.options.campfire=value;
    run.breath?.setCampfire?.(value);
    run.fire?.toggle(value);
    if(value){
      closeAudio(run);
      run.cue=0;run.fallback=false;run.guardedUntil=0;try{Direct.passage?.(0);}catch(_){}
    } else if (typeof Direct.passage !== 'function') {
      try { startAudio(run); } catch (_) {}
    }
    return true;
  }
  function fireSound(enabled){
    const run=active;
    if(!run?.options?.campfire||run.closed||run.calibration)return false;
    if(!enabled&&run.options.sound)run.fireTail=run.elapsed+.35;
    run.options.sound=enabled===true;
    setMicGuard(run,run.mic,run.elapsed);
    return true;
  }
  function correct(label){
    const run=active;
    if(!run?.taps||run.closed||run.calibration||run.mic?.status?.()!=='ready')return false;
    const elapsed=(now()-run.startedAt)/1000;
    if(!run.taps.correct(label,elapsed))return false;
    run.tap={label,at:elapsed};
    return true;
  }
  function resetCorrections(){return !active&&!!root.StillfieldTaps?.reset();}
  function report(index=0,deviceClock=false){
    let data={};
    try {
      const list=(journal||(journal=root.createResetJournal?.()))?.history?.()||[];
      data=root.StillfieldReports.view(list,index,r=>localDate(r,deviceClock));
    }catch{data={error:true};}
    call('chart',JSON.stringify(data));
    return data;
  }
  function watchFire(value){
    if(!active||active.closed||active.preview||active.calibration)return false;
    return active.watch=value===true&&active.options.campfire;
  }
  root.engine = {start, pause, guide, campfire, fireSound, watchFire, correct, resetCorrections, report, stop: () => { if (active) stopRun(active, 'ended', 'Session ended.'); },
    history, preview, heart, heartHistory};
  call('ready');
  root.addEventListener?.('pagehide', pause);
  root.addEventListener?.('visibilitychange', () => { if (root.document?.hidden) pause(); });
}(typeof globalThis !== 'undefined' ? globalThis : this));
