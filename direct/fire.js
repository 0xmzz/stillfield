(function (root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) module.exports = api;
  if (root) root.StillfieldFire = api;
}(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  const clamp = (n, a = 0, b = 1) => Math.max(a, Math.min(b, Number.isFinite(n) ? n : 0));
  const smooth = x => { x = clamp(x); return x * x * (3 - 2 * x); };

  function directionFor(b,display) {
    const dir=display.directionKnown!=null?display:b;
    // Trust a current sound over an older display label. Manual directions
    // and matched examples remain authoritative in paired sessions.
    if(b.active && b.directionKnown && (b.direction==='out'||b.direction==='in') &&
        dir.evidence!=='manual' && dir.evidence!=='pair')return b.direction;
    return dir.directionKnown?dir.direction:'unknown';
  }

  function create() {
    let enabled=false, last=null, onset=null, peak=0, catchAge=Infinity, release=0;
    let wind=0, heat=0, kindling=0, dusk=0, glow=0, draw=0, soft=0, lastRound=1;
    // Strong accepted outward airflow first quenches the visible flame. Its
    // heat remains in the bed and is allowed to relight only after the jet
    // has settled. This prevents a flare in every short gap between breaths.
    let responseTime=.18;
    let envelope=0, rustle=0;
    let fade=0, beatPhase=0, beatRate=0, beatGain=0;
    const beats=[];
    let heartTarget=0, lastBeat=-Infinity, lastBpmTrend=0;
    const empty = {fireWind:0,fireHeat:0,fireCatch:0,fireGrowth:0,fireBed:0,fireQuiet:0,fireReturn:0,
      fireDraw:0,fireSoft:0,fireRustle:0,fireFade:0,fireBeat:0};
    function update(elapsed, b={}, display={}, reading={}) {
      if(!enabled)return {...empty};
      const t=Number.isFinite(elapsed)?elapsed:(last??0);
      const dt=last==null?0:clamp(t-last,0,.25);
      last=t;
      const follow=(from,to,tau)=>from+(to-from)*(-Math.expm1(-dt/tau));
      const valid=reading && b.phase!=='unavailable' &&
        (!reading.status || reading.status==='ready') && !b.interference &&
        !reading.interference && !reading.speech && !b.digitalQuiet && !reading.digitalQuiet;
      const speechBlocked=!!(reading && (reading.interference || reading.speech || b.interference));
      const direction=directionFor(b,display);
      const knownIn=direction==='in',knownOut=direction==='out';
      // Pressure reacts earlier than classification. Suppress the gust
      // while an onset after sustained quiet is being resolved.
      const allowed=valid && b.roundPhase!=='hold' && !knownIn &&
        !b.returning && b.roundPhase!=='recover' && b.phase!=='return';
      const raw=reading?.level??0,on=reading?.on??.003,off=reading?.off??.0018;
      // Detection thresholds measure the room. A quiet room can put two
      // very different mouth sounds over 100 times the onset threshold.
      // Keep that threshold for presence, and scale force separately from
      // a short peak follower with a slow release and a nonzero floor.
      const level=Math.max(0,raw-off),gate=Math.max(.0001,on-off);
      const above=level>.52*gate;
      const audible=allowed && above;
      if(!audible)onset=null;
      else if(onset==null)onset=t;
      const gust=audible && t-onset>=.045;
      if(valid && above && b.active && !b.returning && b.roundPhase!=='recover' && b.roundPhase!=='hold')
        envelope=follow(envelope,level,level>envelope?.116:11);
      else envelope*=Math.exp(-dt/15);
      const scale=Math.max(.0048,gate*3.2)+.32*envelope;
      const intensity=level/(level+scale);
      // An uncertain, brief onset ruffles only the tips until the detector
      // accepts the sound. Do not blow at full strength on the way into an inhale.
      const pressure=.37*intensity+.63*smooth(intensity);
      const strength=knownOut ? .081+1.10*pressure : .041+1.076*pressure;
      // Preserve gradation before classification too. A loud sound cannot
      // turn into a full jet until the segmenter has accepted the onset.
      const provisional=.149+.114*intensity;
      const confirmed=audible && (b.strokeOnset || (b.active && b.ever));
      const target=gust ? (confirmed ? strength : provisional) : 0;
      wind=follow(wind,clamp(target),target>wind?.023:valid?.046:.018);
      // Rustle is a separate, low-energy response. It gives the first
      // uncertain frames and voice-guarded speech a visible shimmer without
      // feeding wind, heat, catch, counting, quiet timing, or Return.
      const rustleAllowed=!b.digitalQuiet && !reading?.digitalQuiet &&
        b.roundPhase!=='hold' && b.roundPhase!=='recover' &&
        b.phase!=='return' && !b.returning && reading?.status!=='unavailable';
      const speechRustle=speechBlocked && rustleAllowed ? clamp(reading?.rustle)*.72 : 0;
      const initialRustle=rustleAllowed && audible && !gust
        ? clamp(.041+.41*intensity) : 0;
      const rustleTarget=Math.max(speechRustle,initialRustle);
      rustle=follow(rustle,rustleTarget,rustleTarget>rustle?.022:.12);
      // A momentary displacement may precede the classifier. Only accepted
      // movement adds stored heat or spreads fire to another piece of wood.
      if(confirmed){
        heat=clamp(heat+dt*(.10+.23*intensity));
        kindling=clamp(kindling+dt*(.09+.085*intensity));
      }else heat*=Math.exp(-dt/18);
      if(!valid){
        peak=release=0;catchAge=Infinity;
      }else if(gust && confirmed){
        peak=Math.max(peak,wind);catchAge=Infinity;release=0;
      }else if(peak>.115){
        // Use the peak of this jet, including a tapering tail. A new
        // jet cancels the pending catch before a short gap can flare.
        const hard=smooth((peak-.30)/.29);
        release=.33+.67*peak;peak=0;
        catchAge=-.39*hard;
        responseTime=.18+.34*hard;
      }
      catchAge+=dt;
      const age=Math.max(0,catchAge);
      const caught=release*(1-Math.exp(-age/responseTime))*Math.exp(-age/1.85);
      // Inhale is a separate visual convention. It gathers the flame and
      // fine embers without applying the outward gust used for an exhale.
      const drawTarget=valid && knownIn && b.active && b.ever && !b.returning && b.roundPhase!=='recover'
        ? clamp(1.13*intensity) : 0;
      draw=follow(draw,drawTarget,drawTarget>draw?.10:.38);

      // Compare a recent three-sample median to the preceding window, all
      // from distinct BLE notifications. Never compare a single sample with
      // a session record. live() may briefly return null at a phase boundary.
      const heart=reading?.heart, ms=reading?.now;
      const fresh=heart && Number.isFinite(ms) && Number.isFinite(heart.at) &&
        Number.isFinite(heart.bpm) && ms>=heart.at && ms-heart.at<3500;
      if(!Number.isFinite(ms) || ms-lastBeat>=5000 || ms<lastBeat ||
          (fresh && heart.at-lastBeat>=5000)){
        beats.length=0;lastBeat=-Infinity;lastBpmTrend=0;
      }
      if(fresh && heart.at-lastBeat>=650){
        lastBeat=heart.at;
        beats.push({bpm:heart.bpm,at:lastBeat});
        while(beats.length>12 || lastBeat-beats[0].at>12000)beats.shift();
        const median=items=>{
          const values=items.map(x=>x.bpm).sort((a,b)=>a-b);
          return values[Math.floor(values.length/2)];
        };
        lastBpmTrend=beats.length<6 ? 0 :
          clamp((median(beats.slice(0,-3))-median(beats.slice(-3))-1.5)/13);
      }
      heartTarget=fresh && valid && b.ever && !b.active &&
        (b.quietSeconds>=1.2 || b.serene || b.returning) ? lastBpmTrend : 0;
      soft=follow(soft,heartTarget,heartTarget>soft?4.5:2.8);
      // The room darkens once and stays settled. A return lights a slow
      // front through the coals until detected release, with no deadline.
      const returning=valid && b.ever && b.returning===true;
      // Quiet time is estimated from the last audible breath. Keep the
      // ambient transition independent of the slower loss of open flame.
      if(valid){
        if(returning)fade=follow(fade,.46,.95);
        else if(b.ever&&!b.active&&b.serene)
          fade=Math.max(fade,clamp((b.quietSeconds-2)/73));
        else if(b.active||!b.ever)fade=follow(fade,0,.24);
      }
      // Rate only. Standard BLE heart samples are not beat timestamps.
      const liveRate=fresh&&heart.bpm>=30&&heart.bpm<=220&&b.ever;
      if(liveRate){
        beatRate=beatRate?follow(beatRate,heart.bpm,.8):heart.bpm;
        beatPhase=(beatPhase+dt*beatRate/60)%1;
        beatGain=follow(beatGain,1,.85);
      }else beatRate=beatGain=0;
      const beat=beatGain*Math.pow(.5-.5*Math.cos(beatPhase*2*Math.PI),3);
      const dim=valid && b.ever && !b.active?smooth((b.quietSeconds-1.6)/5.4):0;
      if(valid)dusk=follow(dusk,returning?.69:dim,returning?1.8:1.04);
      glow=follow(glow,returning?1:0,returning?1.4:1.1);
      if(valid && Number.isFinite(b.round))lastRound=Math.max(lastRound,b.round);
      return {fireWind:clamp(wind),fireHeat:heat,fireCatch:clamp(caught),
        fireGrowth:clamp((lastRound-1)/3),fireBed:kindling,fireQuiet:clamp(dusk),fireReturn:clamp(glow),
        fireDraw:clamp(draw),fireSoft:clamp(soft),fireRustle:clamp(rustle),fireFade:fade,fireBeat:beat};
    }

    function toggle(value) {
      enabled=value===true;
      if(!enabled){
        fade=beatRate=beatGain=beatPhase=0;
        last=onset=null;envelope=0;wind=peak=dusk=glow=draw=soft=rustle=release=0;responseTime=.18;catchAge=Infinity;beats.length=0;lastBeat=-Infinity;lastBpmTrend=heartTarget=0;
      }
      return enabled;
    }
    return {update,toggle};
  }
  return { create, directionFor };
}));
