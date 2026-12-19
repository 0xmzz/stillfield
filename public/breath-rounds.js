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
    var holdStart = 0, recoverStart = 0, lastHold = null, now = 0, holds = [];

    function snapshot(counted, events) {
      return {
        phase: phase, round: round, breaths: breaths, counted: !!counted, events: events || [],
        held: phase === 'hold' ? Math.max(0, now - holdStart) : 0,
        remaining: phase === 'recover' ? Math.max(0, o.recover - (now - recoverStart)) : 0,
        progress: phase === 'recover' ? Math.max(0, Math.min(1, (now - recoverStart) / o.recover)) : 0,
        sincePhase: Math.max(0, now - phaseStart), lastHold: lastHold, holds: holds.slice()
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
          holdStart = lastCue; enter('hold'); events.push('hold-start');
        } else if (!o.live && round > 1 && breaths === 0 && now - phaseStart >= o.idleFinish) {
          enter('done'); events.push('finish');
        }
      } else if (phase === 'hold') {
        if (onset) {
          var resumed = o.live && Number.isFinite(cue.onsetAt) ? Math.min(now, Math.max(holdStart, cue.onsetAt)) : now;
          if (resumed - holdStart < o.falseAlarm || (o.live && cue.pairedRelease)) {
            enter('breathe'); lastCue = now; events.push('hold-cancel');
            if (!detailed || count) { breaths += 1; counted = true; }
          } else {
            lastHold = resumed - holdStart; recoverStart = now; enter('recover'); events.push('hold-end');
          }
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
      enter('breathe');lastCue=now;settleUntil=now;
    }
    return {update: update, forceHold: forceHold, interrupt:interrupt, read: function () { return snapshot(false, []); }, options: o};
  }

  return {createBreathRounds: createBreathRounds, defaults: Object.assign({}, DEFAULTS)};
}));
