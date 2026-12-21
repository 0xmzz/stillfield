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
    let wind=0, heat=0, kindling=0, dusk=0, glow=0, draw=0, soft=0;
    // Strong accepted outward airflow first quenches the visible flame. Its
    // heat remains in the bed and is allowed to relight only after the jet
    // has settled. This prevents a flare in every short gap between breaths.
    let responseTime=.18;
    let envelope=0, rustle=0;
    let fade=0;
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
      // Campfire supplies one authoritative semantic phase. The fallback keeps
      // older browser and replay callers compatible while the native bridge
      // rolls out the explicit phase names.
      const stage=typeof b.campStage==='string' ? b.campStage :
        (b.returning ? 'return' : b.serene ? 'serene' : 'breathing');
      const explicitStage=typeof b.campStage==='string';
      const releaseStage=stage==='release';
      const holdStage=stage==='hold';
      const quietStage=stage==='serene'||holdStage||stage==='rest';
      // Pressure reacts earlier than classification. Suppress the gust
      // while an onset after sustained quiet is being resolved.
      const allowed=valid && !knownIn &&
        (releaseStage || (stage==='breathing' && b.roundPhase!=='hold' &&
         !b.returning && b.roundPhase!=='recover' && b.phase!=='return'));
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
      // The closing exhale is a release gesture. It should move ash and settle
      // the flame, while a normal active breath may still produce a gust.
      const phaseStrength=releaseStage ? Math.min(strength,.34) : strength;
      // Preserve gradation before classification too. A loud sound cannot
      // turn into a full jet until the segmenter has accepted the onset.
      const provisional=.149+.114*intensity;
      const confirmed=audible && (b.strokeOnset || (b.active && b.ever));
      const target=gust ? (confirmed ? phaseStrength : releaseStage ? Math.min(provisional,.18) : provisional) : 0;
      wind=follow(wind,clamp(target),target>wind?.023:valid?.046:.018);
      // Rustle is a separate, low-energy response. It gives the first
      // uncertain frames and voice-guarded speech a visible shimmer without
      // feeding wind, heat, catch, counting, quiet timing, or Return.
      const rustleAllowed=!b.digitalQuiet && !reading?.digitalQuiet &&
        !quietStage && b.roundPhase!=='hold' && b.roundPhase!=='recover' &&
        (releaseStage || (b.phase!=='return' && !b.returning)) && reading?.status!=='unavailable';
      const speechRustle=speechBlocked && rustleAllowed ? clamp(reading?.rustle)*.72 : 0;
      const initialRustle=rustleAllowed && audible && !gust
        ? clamp(.041+.41*intensity) : 0;
      // The first new sound may still be under adjudication. At rest
      // let it stir the ash without lighting a new fire or counting a set.
      const restingRustle=stage==='rest' && valid && b.active && knownOut && above
        ? .26*intensity : 0;
      const rustleTarget=Math.max(speechRustle,initialRustle,restingRustle);
      rustle=follow(rustle,rustleTarget,rustleTarget>rustle?.022:.12);
      // A momentary displacement may precede the classifier. Only accepted
      // movement adds stored heat or spreads fire to another piece of wood.
      if(confirmed && !releaseStage){
        heat=clamp(heat+dt*(.10+.23*intensity));
        kindling=clamp(kindling+dt*(.09+.085*intensity));
      }else heat*=Math.exp(-dt/18);
      if(!valid || releaseStage || holdStage || stage==='rest' || stage==='return'){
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
      const drawTarget=valid && knownIn && b.active && b.ever && !b.returning && !holdStage && stage!=='rest' && b.roundPhase!=='recover'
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
        // A brief catch after the last jet, then a loss of tall flame.
        // Preserve the cooling reached in Serene across the whole closing
        // gesture. Return travels through the seams, never relights the logs.
        if(explicitStage && b.ever && stage==='serene'){
          const gap=Math.max(0,b.quietSeconds||0);
          fade=Math.max(fade,.23*smooth((gap-2)/12)+.77*clamp((gap-3)/72));
        }else if(explicitStage && (stage==='return'||holdStage||releaseStage||stage==='rest')){
          const target=stage==='return'?.46:holdStage?.68:releaseStage?.73:.76;
          fade=follow(fade,Math.max(fade,target),stage==='return'?1.1:holdStage?1.9:2.6);
        }else if(returning)fade=follow(fade,.46,.95);
        else if(holdStage)fade=follow(fade,.58,1.8);
        else if(releaseStage||stage==='rest')fade=follow(fade,.34,2.1);
        else if(b.ever&&!b.active&&b.serene)
          fade=Math.max(fade,clamp((b.quietSeconds-2)/73));
        else if(b.active||!b.ever)fade=follow(fade,0,explicitStage?.34:.24);
      }
      // Rate only. Standard BLE heart samples are not beat timestamps.
      // Heart-rate input is retained for the slow ember-softness trend above.
      // It is deliberately not synthesized into a periodic audible/visual beat.
      const dim=valid && b.ever && (!b.active||quietStage)?smooth((b.quietSeconds-1.6)/5.4):0;
      if(valid){
        if(stage==='return')dusk=follow(dusk,.69,1.8);
        else if(stage==='hold')dusk=follow(dusk,.78,.9);
        else if(stage==='release')dusk=follow(dusk,.58,.55);
        else if(stage==='rest')dusk=follow(dusk,.60,2.4);
        else dusk=follow(dusk,dim,1.04);
      }
      const glowTarget=stage==='return'?(explicitStage?.88:1):stage==='hold'?.56:stage==='release'?.22:0;
      glow=follow(glow,glowTarget,stage==='release'?.55:stage==='hold'?1.5:1.1);
      // Spread depends on the state of the wood, never a set counter.
      return {fireWind:clamp(wind),fireHeat:heat,fireCatch:clamp(caught),
        fireGrowth:smooth((kindling-.35)/.65),fireBed:kindling,fireQuiet:clamp(dusk),fireReturn:clamp(glow),
        fireDraw:clamp(draw),fireSoft:clamp(soft),fireRustle:clamp(rustle),fireFade:fade,
        fireBeat:0};
    }

    function toggle(value) {
      enabled=value===true;
      if(!enabled){
        fade=0;
        last=onset=null;envelope=0;wind=peak=dusk=glow=draw=soft=rustle=release=0;responseTime=.18;catchAge=Infinity;beats.length=0;lastBeat=-Infinity;lastBpmTrend=heartTarget=0;
      }
      return enabled;
    }
    return {update,toggle};
  }
  return { create, directionFor };
}));
