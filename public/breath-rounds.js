(function (root, factory) {
  'use strict';
  var api = factory();
  if (typeof module === 'object' && module.exports) module.exports = api;
  if (root) root.createBreathRounds = api.createBreathRounds;
}(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  /* Hands-free breathing rounds. The only input is "a breath was heard" and the
     clock. A round is: breathe as many times as you like, stop, and the silence
     becomes the hold; the next breath in ends the hold and starts a fixed
     recovery hold; then the next round begins. The wearer sets every length
     except the recovery hold, and nothing here asks for a longer hold. */
  var DEFAULTS = {
    minInterval: 1.6,   // one count per breath even when inhale and exhale are both heard
    minBreaths: 3,      // breaths before a silence can become a hold
    gap: 4.5,           // seconds of silence that start the hold
    falseAlarm: 8,      // a breath this soon after the last one was only a pause
    recover: 15,        // the inhale hold
    settle: 2.5,        // the release after recovery is not counted as a breath
    idleFinish: 75      // no new round started: the session ends by itself
  };

  function createBreathRounds(options) {
    var o = Object.assign({}, DEFAULTS, options || {});
    var phase = 'breathe', round = 1, breaths = 0, lastCue = -Infinity, phaseStart = 0, settleUntil = 0;
    var holdStart = 0, recoverStart = 0, recoveryEnd = -Infinity, releaseStart = -Infinity, releaseEnd = -Infinity;
    var lastHold = null, now = 0, holds = [], campEstimated = false, restEstimated = false,
      restCandidateAt = -Infinity;

    function campStage() {
      if (!o.campfire) return null;
      return phase === 'hold' ? 'serene' : phase === 'recover' ? 'return' :
        phase === 'fullhold' ? 'hold' : phase === 'release' ? 'release' :
        phase === 'rest' ? 'rest' : phase === 'done' ? 'rest' : 'breathing';
    }

    function snapshot(counted, events) {
      var stage=campStage(), stageAt=stage==='serene'?holdStart:stage==='return'?recoverStart:
        stage==='hold'?recoveryEnd:stage==='release'?releaseStart:stage==='rest'?releaseEnd:phaseStart;
      return {
        phase: phase, round: round, breaths: breaths, counted: !!counted, events: events || [],
        held: phase === 'hold' ? Math.max(0, now - holdStart) : 0,
        remaining: phase === 'recover' ? Math.max(0, o.recover - (now - recoverStart)) : 0,
        progress: phase === 'recover' ? Math.max(0, Math.min(1, (now - recoverStart) / o.recover)) : 0,
        sincePhase: Math.max(0, now - phaseStart), lastHold: lastHold, holds: holds.slice(),
        campStage: stage, campEstimated: phase === 'rest' ? !!restEstimated : !!campEstimated,
        campSeconds: stage ? Math.max(0, now - stageAt) : 0,
        // The quiet between the returning inhale and the final release is a
        // real boundary, not a UI timer. Expose it once both endpoints exist.
        returnQuiet: Number.isFinite(recoveryEnd) && Number.isFinite(releaseStart) ?
          Math.max(0, releaseStart - recoveryEnd) : null,
        countedAmount: typeof counted === 'number' ? counted : counted ? 1 : 0
      };
    }
    function enter(next) { phase = next; phaseStart = now; }

    /* cue is either true when a breath was marked (tap, ribs), or, from the
       microphone segmenter, {count, sound, onset}: count a whole breath, a
       breath sound is audible now, a breath sound just began. With the object
       form the silence that becomes the hold is timed from the end of the
       last sound, and the caller decides what one breath is. */
    function update(t, cue) {
      now = Number.isFinite(t) ? Math.max(now, t) : now;
      var events = [], counted = false, detailed = !!cue && typeof cue === 'object';
      var count = detailed ? !!cue.count : !!cue, onset = detailed ? !!cue.onset : !!cue;
      if (detailed && cue.sound && phase === 'breathe' && (breaths > 0 || count)) lastCue = now;
      // The segmenter can report the end of a confirmed sound one frame after
      // it fell below threshold. Use that timestamp for the hold origin so a
      // long pause is measured from the last audible exhale, not the next UI
      // tick. This is deliberately advisory and never creates a hold alone.
      if (detailed && Number.isFinite(cue.soundEndAt) && cue.soundEndAt >= lastCue &&
          phase === 'breathe') lastCue = Math.min(now, cue.soundEndAt);
      if (phase === 'breathe') {
        if (count && now >= settleUntil && (detailed || now - lastCue >= o.minInterval)) {
          breaths += 1; lastCue = now; counted = true;
        } else if (breaths >= o.minBreaths && now - lastCue >= o.gap) {
          holdStart = lastCue; campEstimated=false; enter('hold'); events.push('hold-start');
        } else if (!o.live && round > 1 && breaths === 0 && now - phaseStart >= o.idleFinish) {
          enter('done'); events.push('finish');
        }
      } else if (phase === 'hold') {
        if (onset) {
          var resumed = o.live && Number.isFinite(cue.onsetAt) ? Math.min(now, Math.max(holdStart, cue.onsetAt)) : now;
          if (resumed - holdStart < o.falseAlarm || (o.live && cue.pairedRelease)) {
            enter('breathe'); campEstimated=false; lastCue = now; events.push('hold-cancel');
            if (!detailed || count) { breaths += 1; counted = true; }
          } else {
            lastHold = resumed - holdStart;
            // Campfire's return clock begins at the actual returning inhale
            // onset, not at the detector's later confirmation frame.
            recoverStart = o.campfire ? resumed : now;
            campEstimated = o.campfire && (campEstimated || cue.estimatedReturn===true);
            enter('recover'); events.push('hold-end');
          }
        }
      } else if (phase === 'recover' && o.campfire) {
        // The returning inhale has ended. Its following quiet interval is a
        // separate full-lung hold, with no preset duration or countdown.
        if (cue.recoveryEnd && (cue.recoveryEndKnown || cue.recoveryEndEstimated)) {
          recoveryEnd = Number.isFinite(cue.recoveryEndAt) ? Math.min(now, cue.recoveryEndAt) : now;
          campEstimated = campEstimated || cue.recoveryEndEstimated === true;
          enter('fullhold'); events.push('recovery-end');
        }
      } else if (phase === 'fullhold' && o.campfire) {
        // A release requires sustained evidence. A direction inferred from
        // the sequence carries an estimate flag through the saved record.
        if (cue.releaseStart && (cue.releaseKnown || cue.releaseEstimated)) {
          releaseStart = Number.isFinite(cue.releaseStartAt) ? Math.min(now, cue.releaseStartAt) : now;
          campEstimated = campEstimated || cue.releaseEstimated === true;
          enter('release'); events.push('release-start');
        }
      } else if (phase === 'release' && o.campfire) {
        if (cue.releaseEnd && (cue.releaseKnown || cue.releaseEndEstimated)) {
          releaseEnd = Number.isFinite(cue.releaseEndAt) ? Math.min(now, cue.releaseEndAt) : now;
          var completedEstimated = campEstimated || cue.releaseEndEstimated === true;
          holds.push({round: round, breaths: breaths, hold: lastHold,
            completed: true, estimated: completedEstimated, releasedAt: releaseEnd,
            recoveryAt: recoverStart,
            returnQuiet: Number.isFinite(recoveryEnd) && Number.isFinite(releaseStart) ?
              Math.max(0, releaseStart - recoveryEnd) : null});
          events.push('round-end');
          events.push('release-end');
          campEstimated = false; restEstimated = completedEstimated;
          restCandidateAt = -Infinity;
          enter('rest');
        }
      } else if (phase === 'rest' && o.campfire) {
        // Keep the last set's pulse and counts intact until we see one
        // actual cycle. Don't wait for two inhale counts and replay both.
        if (cue.blocked || now - restCandidateAt > o.falseAlarm) restCandidateAt = -Infinity;
        if (cue.restartFirst) restCandidateAt = now;
        if (!cue.blocked && (cue.restartSingle ||
            (cue.restartPair && Number.isFinite(restCandidateAt)))) {
          round += 1; breaths = 1; counted = true;
          restCandidateAt = -Infinity;
          recoveryEnd = releaseStart = releaseEnd = -Infinity;
          restEstimated = false;
          lastCue = now; enter('breathe'); events.push('next-start');
        }
      } else if (phase === 'recover') {
        // Live sound follows the next cycle, even if it arrives immediately.
        // The original timed rounds keep their preset recovery clock.
        if (o.live ? count && now > recoverStart : now - recoverStart >= o.recover) {
          holds.push({round: round, breaths: breaths, hold: lastHold});
          events.push('round-end');
          round += 1; breaths = o.live ? 1 : 0; lastCue = o.live ? now : -Infinity;
          settleUntil = now + (o.live ? 0 : o.settle); counted=!!o.live; enter('breathe');
        }
      }
      return snapshot(counted, events);
    }
    // A manual start for the hold, for when the room is too noisy to hear silence.
    function forceHold(t) {
      now = Number.isFinite(t) ? Math.max(now, t) : now;
      if (phase !== 'breathe' || breaths < 1) return false;
      holdStart = now; enter('hold'); return true;
    }
    function interrupt() {
      if(!o.live)return;
      // A quiet Campfire rest is a completed set, not a transient detector
      // interruption. Preserve it across microphone reconnects and gaps.
      // An interrupted release is no longer a confirmed outward boundary. Go
      // back to the full-lung hold and require a fresh, credible release.
      if(o.campfire && phase === 'rest'){restCandidateAt=-Infinity;return;}
      // Preserve an accepted return across a drop. Only *new*, clean
      // microphone samples can certify a subsequent quiet boundary.
      if(o.campfire && (phase === 'hold'||phase === 'recover')){campEstimated=true;return;}
      if(o.campfire && phase === 'release') {
        campEstimated = true;
        releaseStart = releaseEnd = -Infinity;
        enter('fullhold');
        return;
      }
      if(o.campfire && phase === 'fullhold'){campEstimated=true;return;}
      enter('breathe');lastCue=now;settleUntil=now;
    }
    function leaveRest(){
      if(phase!=='rest')return;
      round++;breaths=0;restCandidateAt=-Infinity;
      restEstimated=campEstimated=false;lastCue=now;enter('breathe');
    }
    return {update: update, forceHold: forceHold, interrupt:interrupt, leaveRest:leaveRest, read: function () { return snapshot(false, []); }, options: o};
  }

  return {createBreathRounds: createBreathRounds, defaults: Object.assign({}, DEFAULTS)};
}));
