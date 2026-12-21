(function (root, factory) {
  'use strict';
  var api = factory();
  if (typeof module === 'object' && module.exports) module.exports = api;
  if (root) root.createBreathPhases = api.createBreathPhases;
}(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  /* Turns the microphone level into whole breaths.

     1. Segment. A breath sound starts when the level stays above the room for
        a moment and ends when it falls back, or dips well under its own peak
        (the turn between breathing in and breathing out).
     2. Label. Every sound gets three measurements: how much low rumble it has
        (air blown onto the microphone), how much hiss, and how loud it peaks.
        Once a few sounds are in, the measurement that splits them into two
        clear groups is used to tell inhales from exhales. Which group is which
        comes from independent cues. Direct uses a validated profile or
        agreement between the two side bands. Alternation can keep a count
        when the sound is ambiguous, but cannot train a Direct profile.
     3. Assemble. An inhale opens a breath and counts it. The exhale that
        follows belongs to the same breath however long the pause at the top.
        If only one sound per breath is audible, each sound is one breath.

     Only levels are read. No audio is kept. */
  var DEFAULTS = {
    startHold: .06,     // seconds above the room before a sound begins
    confirm: .25,       // a sound this long is a breath sound, not a click
    hang: .18,          // seconds below before a sound ends
    dip: .18,           // falling under this share of its peak ends a sound
    merge: .7,          // the same kind of sound again this soon is one sound
    history: 18,        // sounds used to learn the two groups
    learnAfter: 6,      // sounds needed before the groups are trusted
    separation: 2.2,    // how far apart the two groups must sit
    singleGap: 1.2,     // pauses this long between all sounds: one sound per breath
    hear: 'auto'        // 'auto' | 'both' | 'single'
  };
  var FEATURES = ['tilt', 'hiss', 'loud'];
  // With nothing else to go on: an exhale blows on the microphone, so it has
  // more rumble, less hiss and a higher peak than an inhale.
  var PRIOR = {tilt: 1, hiss: -1, loud: 1};

  function db(ratio) { return 10 * Math.log(Math.max(1e-9, ratio)) / Math.LN10; }
  function mean(values) { var s = 0; for (var i = 0; i < values.length; i += 1) s += values[i]; return values.length ? s / values.length : 0; }
  function quantile(values, q) {
    if (!values.length) return 0;
    var sorted = values.slice().sort(function (a, b) { return a - b; });
    return sorted[Math.min(sorted.length - 1, Math.max(0, Math.floor(q * (sorted.length - 1) + .5)))];
  }

  // Best two-group split of one measurement. Returns null when one group.
  function split(values, minScore) {
    if (values.length < 4) return null;
    var sorted = values.slice().sort(function (a, b) { return a - b; }), best = null;
    var least = Math.max(2, Math.ceil(sorted.length * .25));
    for (var cut = least; cut <= sorted.length - least; cut += 1) {
      var low = sorted.slice(0, cut), high = sorted.slice(cut), a = mean(low), b = mean(high), spread = 0;
      for (var i = 0; i < sorted.length; i += 1) { var d = sorted[i] - (i < cut ? a : b); spread += d * d; }
      var score = (b - a) / (Math.sqrt(spread / sorted.length) + .6);
      if (!best || score > best.score) best = {low: a, high: b, score: score};
    }
    return best && best.score >= minScore ? best : null;
  }

  function createBreathPhases(options) {
    var o = Object.assign({}, DEFAULTS, options || {});
    var seg = null, aboveSince = null, tailCeil = 0, lastEnd = -Infinity, lastT = null;
    var history = [], anchors = {in: [], out: []}, model = o.profile || null, mode = o.hear==='single'?'single':model?'learned':'alternate';
    var breath = null, lastBreath = null, breaths = 0, lastLabel = null, lastSegment = null;
    var nextAnchor = null, nextAnchorUntil = 0, release = false, releaseUntil = 0, strongest = 0, log = [];

    // A user correction is a short-lived onset hint. It may split a confirmed
    // mouth stroke only after a sustained neighbouring sound, and it never
    // becomes an acoustic-training example.
    function tapLabel(frame, t, level, on) {
      if (!o.direct || !o.mouth || frame?.interference || !Number.isFinite(t) ||
          !Number.isFinite(level) || !Number.isFinite(on) || on <= 0) return null;
      var value = frame.tapStart;
      return value === 'in' || value === 'out' ? value : null;
    }

    function features(s) {
      var out = {loud: 2 * db(s.peak / Math.max(1e-6, s.on))};
      if (s.hasBands) { out.tilt = db(s.low / Math.max(1e-12, s.mid)); out.hiss = db(s.high / Math.max(1e-12, s.mid)); }
      return out;
    }
    function swap(label) {
      return label === 'in' ? 'out' : label === 'out' ? 'in' : label;
    }
    function orient(label) {
      // Apply a stored correction once, after training in microphone space.
      return o.direct && o.reverseDirections ? swap(label) : label;
    }
    function rawDirection(f) {
      if (!Number.isFinite(f.tilt) || !Number.isFinite(f.hiss)) return null;
      // Inhale is relatively hiss-heavy and low-rumble-light. Exhale is the
      // converse. Require both side bands to agree so speech or one missed
      // side-band cannot reverse an entire run.
      if (f.tilt <= -4 && f.hiss >= -8) return 'in';
      if (f.tilt >= 3 && f.hiss <= -12) return 'out';
      return null;
    }
    function learn() {
      if(o.profile)return; // A validated calibration stays fixed throughout the session.
      // Use independent side-band votes, never previous classifier outputs,
      // forced Return labels or the user's final orientation correction.
      const source=o.direct?history.filter(h=>h.raw):history;
      const examples=o.direct ? {
        in:source.filter(h=>h.raw==='in').map(h=>h.features),
        out:source.filter(h=>h.raw==='out').map(h=>h.features)
      } : anchors;
      model = null;
      if (source.length >= o.learnAfter) {
        FEATURES.forEach(function (name) {
          var values = source.map(function (h) { return h.features[name]; }).filter(function (v) { return typeof v === 'number' && isFinite(v); });
          if (values.length < source.length) return;
          var found = split(values, o.separation);
          if (!found || (model && model.score >= found.score)) return;
          // Which group is the inhale: the one nearer the known inhales and
          // further from the known exhales. Without any, the physical guess.
          var ins = examples.in.map(a=>a[name]).filter(isFinite);
          var outs = examples.out.map(a=>a[name]).filter(isFinite);
          var vote = 0;
          if (ins.length) vote += Math.abs(mean(ins) - found.high) - Math.abs(mean(ins) - found.low);
          if (outs.length) vote -= Math.abs(mean(outs) - found.high) - Math.abs(mean(outs) - found.low);
          var inhaleLow = Math.abs(vote) > .15 * (found.high - found.low) ? vote > 0 : PRIOR[name] > 0;
          if (o.sync || o.direct) {
            // A loud/quiet split by itself says nothing about direction.
            const middle=(found.low+found.high)/2;
            if (ins.length<2 || outs.length<2 ||
                ins.filter(v=>(v<middle)===inhaleLow).length<ins.length*.66 ||
                outs.filter(v=>(v<middle)!==inhaleLow).length<outs.length*.66) return;
          }
          // Direct capture must prefer calibrated spectral colour. Loudness
          // alone changes with distance and speech and is not a direction cue.
          if (o.direct && name === 'loud') return;
          model = {feature: name, score: found.score, low: found.low, high: found.high, inhaleLow: inhaleLow};
        });
      }
      if (o.hear === 'single') mode = 'single';
      else if (model) mode = 'learned';
      else if (o.hear === 'both' || history.length < 5) mode = 'alternate';
      else {
        var gaps = history.slice(1).map(function (h) { return h.gap; }).filter(function (g) { return g < 6; });
        mode = gaps.length >= 4 && quantile(gaps, .25) >= o.singleGap ? 'single' : 'alternate';
      }
    }
    function classifyResult(s) {
      if (s.forced) return {label: s.forced, known: true, explicit: true};
      if (mode === 'single') return {label: 'breath', known: false, explicit: false};
      var expected = !s.resume && lastLabel === 'in' && breath && breath.exhale == null ? 'out' : 'in';
      // Mouth breathing can move both sounds into the same loudness group.
      // After a clear break, favour a complete pair over repeated exhalations.
      const pair = inferred => o.sync && !o.direct && !s.resume && lastLabel===inferred && s.gap>=.12 &&
        lastSegment?.duration>=.30 ? expected : inferred;
      if(model?.feature==='dual'){
        const f=features(s);
        const check=globalThis.StillfieldCheck;
        const prediction=check?.classify?.(model,[f.tilt,f.hiss,f.loud,...(s.shape||[])]);
        // A mouth-trained model may abstain. Keep timing/count semantics, but
        // never turn an uncertain acoustic vector into a confident direction.
        return prediction?{label:orient(pair(prediction>0?'in':'out')),known:true}:{label:expected,known:false};
      }
      if (mode === 'learned') {
        var value = features(s)[model.feature], middle = (model.low + model.high) / 2;
        if (Math.abs(value - middle) > .15 * (model.high - model.low)) return {label:orient(pair((value < middle) === model.inhaleLow ? 'in' : 'out')),known:true};
      }
      var acoustic=o.direct&&!o.profile&&rawDirection(features(s));
      if(o.direct&&o.mouth&&s.wide&&!o.profile&&s.shape?.length===6){
        // The wider input uses different side-band cutoffs. Require a
        // consistent spectral centre and bass/treble contrast. Broadband
        // noise and loudness by themselves supply no direction.
        const f=features(s),bands=[290,550,900,1350,2050,3250];
        const weight=s.shape.map(db=>10**(db/10));
        const center=bands.reduce((sum,hz,i)=>sum+hz*weight[i],0)/weight.reduce((a,b)=>a+b,0);
        const balance=f.hiss-f.tilt;
        acoustic=center<910&&balance< -5?'out':center>1450&&balance>4?'in':null;
      }
      if (acoustic) return {label:orient(acoustic),known:true};
      return {label: expected, known:false, explicit:false};
    }
    function classify(s) {
      var result=classifyResult(s);
      s.directionKnown=!!result.known;
      return result.label;
    }
    function record(b) {
      return b && {n: b.n, inhale: b.inhale, top: b.top, exhale: b.exhale, depth: strongest > 0 && b.power > 0 ? Math.min(1, b.power / strongest) : null, counted: b.counted};
    }

    // A sound has lasted long enough to be a breath sound: decide what it is.
    function confirm(s, t, events) {
      s.confirmed = true;
      if (release && s.start <= releaseUntil && !(mode === 'learned' && classify(s) === 'in')) {
        s.label = 'release'; release = false; breath = null; lastLabel = null; return;
      }
      release = false;
      if (nextAnchor) {
        // A speaker can bias the acoustics of the returning breath. Compare
        // later frames to its actual onset so a forced label cannot split it.
        if(o.direct)s.onsetLabel=classifyResult(s).label;
        s.forced = nextAnchor; s.anchor = nextAnchor; nextAnchor = null;
        nextAnchorUntil = 0;
      }
      var result = classifyResult(s), label = result.label, gap = s.start - lastEnd;
      if(o.direct&&(!o.profile||o.mouth)&&!s.forced&&o.hear!=='single'&&(s.valley||gap>=.21)&&gap<o.merge&&
        lastSegment?.duration>=(o.mouth?.245:.32)&&lastLabel&&breath){
        // The same hiss can accompany both halves of a mouth breath. After
        // a real break, two similar sustained strokes can't be merged forever
        // into one inhale. Preserve the approximate pair count without using
        // the guessed orientation for a label or as a training example.
        const now=features(s),prior=lastSegment.features;
        const same=rawDirection(now)&&rawDirection(now)===rawDirection(prior);
        const similar=Math.abs(now.tilt-prior.tilt)<4&&Math.abs(now.hiss-prior.hiss)<4;
        if((same||similar)&&(!o.profile||!result.known||result.label===lastSegment.onset)){
          // A fallback for counting can disagree with the actual onset.
          // Compare later frames to the sound, or one constant release can
          // appear to change direction in the middle of a correction.
          s.onsetLabel=result.label;
          // A first mouth sound can look like an exhale, too. Treat the
          // second matching sound as the rest of that first cycle once,
          // without retroactively asserting that we heard an inhale.
          if(o.mouth&&lastLabel==='out'&&breath.inhale==null&&!breath.pairedSounds){
            breath.pairedSounds=true;events.cyclePaired=true;label='out';
          }else label=lastLabel==='in'&&breath.exhale==null?'out':'in';
          result.known=false;s.ambiguous=true;
        }
      }
      s.label = label;
      s.directionKnown = !!result.known;
      if (label === lastLabel && gap < (label === 'out' ? o.merge * 1.7 : o.merge) && breath && lastSegment) { s.continues = true; return; }   // one sound in two parts
      if (label === 'out' && breath && breath.inhale != null && breath.exhale == null) {
        breath.top = Math.max(0, gap); breath.exhale = 0; events.cyclePaired=true;
      } else if (o.campfire && o.mouth && !s.forced && label==='in' && lastLabel==='out' &&
                 breath && breath.inhale==null && !breath.pairedSounds &&
                 lastSegment?.duration>=.245 && gap<o.merge) {
        // The first mouth sound can be labelled outward even when the
        // direction is reversed. Pair the two distinct halves for counting
        // only, without flipping their reported directions or training data.
        breath.inhale=0;breath.pairedSounds=true;events.cyclePaired=true;
      } else {
        // A new breath: an inhale, a lone sound, or an exhale whose inhale was too quiet to hear.
        breath = {n: breaths + 1, inhale: label === 'out' ? null : 0, top: null, exhale: label === 'out' ? 0 : null, power: 0, counted: true};
        breaths += 1; events.count = true;
      }
      lastLabel = label;
    }
    function close(s) {
      var duration = Math.max(0, s.end - s.start);
      lastEnd = s.end; tailCeil = s.relative && (!o.sync||s.confirmed) ? s.endLevel * 1.4 : 0;
      if (!s.confirmed) return;
      var f = features(s), power = s.sum / Math.max(1e-6, s.on);
      if (s.label !== 'release') {
        history.push({features: f, gap: s.gap, label: s.label, raw:o.direct&&!s.forced&&!s.manual&&!s.ambiguous&&!s.continues&&duration>=.27?rawDirection(f):null}); if (history.length > o.history) history.shift();
        // Only explicit anchors orient the learned clusters. An inferred
        // alternating label is deliberately excluded to prevent reversal.
        if (s.anchor) { anchors[s.anchor].push(f); if (anchors[s.anchor].length > 8) anchors[s.anchor].shift(); }
        if (breath) {
          var part = s.label === 'out' ? 'exhale' : 'inhale';
          breath[part] = (s.continues ? breath[part] + Math.max(0, s.gap) : 0) + duration;
          if (part === 'inhale') { breath.power = (s.continues ? breath.power : 0) + power; strongest = Math.max(strongest, breath.power); }
          lastBreath = record(breath);
        }
        lastSegment = {features:f, label:s.label, onset:s.onsetLabel||s.label, duration:duration};
        learn();
      }
      log.push([+s.start.toFixed(2), +duration.toFixed(2), s.label === 'in' ? 'i' : s.label === 'out' ? 'o' : s.label === 'release' ? 'r' : 'b',
        f.tilt == null ? null : +f.tilt.toFixed(1), f.hiss == null ? null : +f.hiss.toFixed(1), +f.loud.toFixed(1)]);
      if (log.length > 400) log.shift();
    }

    // A nose or mouth turn may have no clear dip. Keep a second, short
    // candidate until the opposite spectral colour persists. A change in
    // loudness alone or a single burst must not create another breath.
    function changesDirection(s,frame) {
      if(!s.confirmed||s.end-s.start<.32||!s.hasBands||frame.interference||
         !(frame.level>=frame.on)||frame.low==null||frame.high==null)return false;
      const tilt=2*db(frame.low/frame.level),hiss=2*db(frame.high/frame.level);
      if(model?.feature==='dual'){
        const vote=globalThis.StillfieldCheck.classify(model,[tilt,hiss,2*db(frame.level/frame.on),...(frame.shape||[])]);
        return vote!==0&&orient(vote>0?'in':'out')!==(s.onsetLabel||s.label);
      }
      if(model && model.feature!=='loud'){
        const value=model.feature==='tilt'?tilt:hiss;
        const mid=(model.low+model.high)/2;
        if(Math.abs(value-mid)<.23*(model.high-model.low))return false;
        return orient(((value<mid)===model.inhaleLow)?'in':'out')!==(s.onsetLabel||s.label);
      }
      const base=features(s),lo=tilt-base.tilt,hi=hiss-base.hiss;
      return lo*hi<0 && Math.min(Math.abs(lo),Math.abs(hi))>3.5 && Math.abs(lo-hi)>15;
    }

    /* t in seconds. frame: {level, on, off, low, high} where level, low and
       high are the levels of the mid, low and high bands, and on / off are the
       thresholds for the mid band. */
    function update(t, frame) {
      var events = {active: false, confirmed: false, count: false, label: null, ended: false, directionKnown: false, endedKnown: false};
      var dt = lastT === null ? 0 : Math.max(0, Math.min(.25, t - lastT)); lastT = t;
      if (!frame || !(frame.on > 0)) return finishFrame(events);
      var level = Math.max(0, frame.level || 0), on = frame.on, off = Math.min(on * .9, frame.off > 0 ? frame.off : on * .7);
      if (nextAnchor && nextAnchorUntil > 0 && t > nextAnchorUntil) {
        nextAnchor = null; nextAnchorUntil = 0;
      }
      var explicit = tapLabel(frame, t, level, on);
      if(explicit&&level<on&&o.direct&&o.mouth){
        // A release can lead the microphone by a few frames. Only a
        // subsequently confirmed sound can consume this hint.
        if(seg?.confirmed){seg.hint=explicit;seg.hintUntil=t+.32;}
        else {nextAnchor=explicit;nextAnchorUntil=t+.45;}
      }
      if(!explicit&&level>=on&&seg?.hint&&t<=seg.hintUntil){
        explicit=seg.hint;seg.hint=null;
      }
      if (explicit && level >= on) {
        if (seg && seg.confirmed && seg.end - seg.start >= .30 && explicit !== seg.label) {
          // A contradictory tap on a flat, constant stroke is not enough.
          // Seed a split only when the spectrum or side-band energy has moved
          // in the direction the user selected. The normal .12 s persistence
          // below still has to elapse before the previous segment is closed.
          var sf = features(seg), tapTilt = frame.low != null ? 2 * db(frame.low / Math.max(1e-12, level)) : null,
              tapHiss = frame.high != null ? 2 * db(frame.high / Math.max(1e-12, level)) : null;
          var spectralShift = Number.isFinite(tapTilt) && Number.isFinite(tapHiss) &&
            Number.isFinite(sf.tilt) && Number.isFinite(sf.hiss) &&
            (Math.abs(tapTilt - sf.tilt) >= 3 || Math.abs(tapHiss - sf.hiss) >= 3);
          var riseAfterDip = seg.below !== null ||
            (Number.isFinite(seg.recentDipAt) && t - seg.recentDipAt <= Math.max(.18, o.hang * 1.25)) ||
            (seg.valleyAt!=null&&t-seg.valleyAt<=.24&&level>=seg.valleyMin*1.65);
          if (spectralShift || riseAfterDip) {
            seg.turn = {start:t,mid:0,low:0,high:0,peak:level,sum:0,on:on,hasBands:frame.low != null && frame.high != null,
              wide:frame.wide, endLevel:level,below:null,confirmed:false,relative:false,manual:true,forcedLabel:explicit,
              // Mouth captures can be a short, fast stroke. Require enough
              // body to reject a click, but do not wait past the stroke's
              // natural turn when the user is breathing quickly.
              confirmAfter:Math.max(o.mouth ? .16 : o.confirm, .16)};
          }
        } else if (!seg || !seg.confirmed) {
          nextAnchor = explicit; nextAnchorUntil = t + .65;
        } else if (explicit === seg.label) {
          // A correction of the current direction marks the stroke as manual
          // for learning, while leaving its count and timing untouched.
          seg.manual = true;
        }
      }
      if (level < off) tailCeil = 0;
      if(o.direct&&seg?.confirmed&&o.hear!=='single'){
        // Two mouth strokes can have virtually the same spectrum. A deep
        // trough followed by sustained renewed flow gives a timing boundary
        // without assigning a confident direction. A fading tail, a click,
        // speech or a flat microphone level cannot supply both sides.
        if(o.mouth && !frame.interference && !frame.recovering && !frame.afterVoice &&
            seg.end-seg.start>=.245 && seg.peak>=on*1.8 && level<=seg.peak*.19){
          if(seg.valleyAt==null || level<=seg.valleyMin){
            seg.valleyAt=t;seg.valleyMin=level;
          }
        }
        if(seg.valleyAt!=null && t-seg.valleyAt>.36)seg.valleyAt=null;
        const renewed=seg.valleyAt!=null && t-seg.valleyAt>=.015 &&
          level>=Math.max(on,seg.peak*.30,seg.valleyMin*2.15);
        if(seg.turn && (frame.interference||level<off))seg.turn=null;
        if(changesDirection(seg,frame)||renewed||seg.turn?.manual||seg.turn?.valley){
          if(!seg.turn)seg.turn={start:t,mid:0,low:0,high:0,peak:0,sum:0,on,hasBands:true,wide:frame.wide,
            endLevel:level,below:null,confirmed:false,relative:false,confirmAfter:o.confirm};
          const next=seg.turn;
          if(renewed)next.valley=true;
          if(t-next.start<.12){
            next.end=t;next.peak=Math.max(next.peak,level);next.turnPeak=next.peak;
            next.sum+=level*dt;next.mid+=level*level*dt;
            next.low+=frame.low*frame.low*dt;next.high+=frame.high*frame.high*dt;
            if(frame.shape&&(model?.feature==='dual'||o.mouth)){
              if(!next.shape){next.shape=frame.shape.slice();next.frames=1;}
              else {next.frames++;next.shape.forEach((v,i)=>next.shape[i]+=(frame.shape[i]-v)/next.frames);}
            }
            return finishFrame(events);
          }
          next.gap=Math.max(0,next.start-seg.end);
          var endedSegment=seg; close(seg);events.ended=true;events.label=endedSegment.label;events.endedKnown=!!endedSegment.directionKnown;
          events.endedDuration=seg.end-seg.start;seg=next;
          if (next.manual && next.forcedLabel) {
            seg.forced = next.forcedLabel; seg.anchor = next.forcedLabel; seg.manual = true;
          }
        }else if(!seg.turn?.manual) seg.turn=null;
      }
      if (!seg) {
        if (level >= Math.max(on, tailCeil)) {
          if (aboveSince === null) aboveSince = t;
          if (t - aboveSince >= o.startHold) {
            seg = {start: aboveSince, end: t, on: on, peak: level, sum: 0, mid: 0, low: 0, high: 0, hasBands: frame.low != null && frame.high != null,
              below: null, confirmed: false, gap: aboveSince - lastEnd, endLevel: level, relative: false,
              resume:!!frame.resume,wide:frame.wide,
              // Direct mouth mode gets a bounded early confirmation so a
              // rapid half-breath is still classified before it turns.
              confirmAfter:Math.max(o.mouth ? .16 : o.confirm,(o.sync||o.direct)&&frame.cautious?(frame.afterVoice?.40:.21):o.confirm)};
            aboveSince = null;
          }
        } else aboveSince = null;
      }
      if (seg) {
        // A brief, loud intake can be followed by much quieter sustained
        // airflow. Before confirmation measure continuity against the room.
        // Use the body of the sound for turn detection, keeping the full
        // peak only for the existing acoustic features.
        var dipLine=(seg.turnPeak??seg.peak)*o.dip;
        // Direct capture has deliberately short confirmation latency. Keep a
        // strong onset joined to its soft tail, but still let a real turn end
        // the stroke once it has been confirmed.
        var directTail = o.direct ? Math.min(on,dipLine) : dipLine;
        // Mouth exhalations often decay below the attack threshold while air
        // is still audible. Keep a bounded soft tail after confirmation. The
        // stricter floor remains in force before confirmation, so room noise
        // and speech cannot create a segment.
        var softTail = o.direct && o.mouth && seg.confirmed
          ? Math.max(off*.55,Math.min(on,(frame.ambient||0)*1.33)) : directTail;
        var floor = Math.max(seg.confirmed && o.direct && o.mouth ? off * .55 : off,
          (o.sync&&!seg.confirmed) ? Math.min(on,dipLine) : softTail);
        if (level >= floor) {
          // Keep a short memory of a below-floor dip. The tap arrives on the
          // returning frame, after `below` has been cleared, so a dip+rise
          // still corroborates an explicit contradictory direction.
          if (seg.below !== null) seg.recentDipAt = seg.below;
          seg.below = null; seg.end = t; seg.peak = Math.max(seg.peak, level);
          if(o.sync||o.direct)seg.turnPeak=seg.confirmed?Math.max(seg.turnPeak||0,level):Math.min(seg.peak,level*2.35);
          seg.sum += level * dt; seg.mid += level * level * dt;
          if(frame.shape&&(model?.feature==='dual'||o.mouth)){
            if(!seg.shape){seg.shape=frame.shape.slice();seg.frames=1;}
            else{
              seg.frames++;
              for(let i=0;i<seg.shape.length;i++)seg.shape[i]+=(frame.shape[i]-seg.shape[i])/seg.frames;
            }
          }
          if (seg.hasBands) { seg.low += frame.low * frame.low * dt; seg.high += frame.high * frame.high * dt; }
        } else {
          if (seg.below === null) { seg.below = t; seg.endLevel = level; seg.relative = level >= off; }
          if (t - seg.end >= o.hang) {
            var endedSegment=seg; close(seg); events.ended = true; events.label = endedSegment.label || null;
            events.endedKnown=!!endedSegment.directionKnown;
            if(o.direct)events.endedDuration=Math.max(0,endedSegment.end-endedSegment.start);
            seg = null;
          }
        }
        if (seg && !seg.confirmed && seg.end - seg.start >= seg.confirmAfter) {
          // Give uncertain onsets a little more sound. The timestamp still
          // refers to the first audible frame. A short breath still counts.
          confirm(seg, t, events); events.confirmed = true; events.label = seg.label;
        }
      }
      return finishFrame(events);
    }
    function finishFrame(events) {
      events.active = !!seg && seg.confirmed;
      events.sounding = seg && seg.confirmed ? seg.label : null;
      if (seg && seg.confirmed) events.directionKnown=!!seg.directionKnown;
      if(o.direct)events.continuation=!!seg?.continues;
      if(o.sync || o.direct) {
        events.duration=seg?.confirmed ? Math.max(0,seg.end-seg.start) : 0;
        events.sinceEnd=seg?.confirmed?Math.max(0,lastT-seg.end):Math.max(0,lastT-lastEnd);
      }
      events.breaths = breaths; events.mode = mode;
      events.breath = seg && breath && seg.confirmed && seg.label !== 'release' ? liveBreath() : lastBreath;
      return events;
    }
    // The breath in progress, with the sounding part's length so far.
    function liveBreath() {
      var b = record(breath), part = seg.label === 'out' ? 'exhale' : 'inhale';
      b[part] = (seg.continues ? breath[part] + Math.max(0, seg.gap) : 0) + (seg.end - seg.start);
      return b;
    }

    return {
      update: update,
      // The round knows what some sounds are; that teaches which group is which.
      anchorNext: function (label) { nextAnchor = label === 'out' ? 'out' : 'in'; },
      anchorLast: function (label) {
        if (!lastSegment || (label !== 'in' && label !== 'out')) return;
        anchors[label].push(lastSegment.features); if (anchors[label].length > 8) anchors[label].shift();
        learn();
      },
      // After the inhale hold the next sound is the breath being let go, not a breath to count.
      expectRelease: function (t, seconds) { release = true; releaseUntil = t + (seconds || 8); breath = null; lastLabel = null; },
      newRound: function () { breath = null; lastLabel = null; lastBreath = null; nextAnchor = 'in'; },
      // Forget pairing across a set boundary without forcing a direction
      // or dropping the start of the next stroke in a gapless transition.
      clearPair: function () { breath=null; lastLabel=null; lastBreath=null; lastSegment=null; },
      // Discard a segment spanning setup, tracking loss or a muted microphone.
      // Only the learned acoustic profile survives a break in capture.
      interrupt: function () {
        seg=null;aboveSince=null;lastT=null;lastEnd=-Infinity;tailCeil=0;lastLabel=null;
        lastSegment=null;breath=null;lastBreath=null;nextAnchor=null;nextAnchorUntil=0;release=false;
      },
      read: function () { return {breaths: breaths, mode: mode, feature: model ? model.feature : null, score: Number.isFinite(model?.score) ? +model.score.toFixed(2) : null, inhaleLow: model?.inhaleLow ?? null, breath: lastBreath}; },
      log: function () { return log.slice(); },
      options: o
    };
  }

  return {createBreathPhases: createBreathPhases, split: split, defaults: Object.assign({}, DEFAULTS)};
}));
