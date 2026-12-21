(function (root, factory) {
  'use strict';
  var api = factory();
  if (typeof module === 'object' && module.exports) module.exports = api;
  if (root) root.StillfieldPulse = api;
}(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  var PHASES = {breathing: true, serene: true, 'return': true, release: true, rest: true};
  var MAX_TRANSITIONS = 256;
  var MAX_ROUNDS = 64;
  var STALE_MS = 5000;
  var LATE_MS = 2000;
  var MIN_DELTA_COUNT = 3;
  var MAX_BPM = 240;
  var MAX_TRACE = 1600;

  function finite(n) { return typeof n === 'number' && isFinite(n); }
  function validTime(n) { return finite(n) && n >= 0; }

  function median(hist, count) {
    if (!count) return null;
    var low = null;
    var high = null;
    var seen = 0;
    var middle = (count - 1) / 2;
    for (var bpm = 1; bpm <= MAX_BPM; bpm++) {
      var n = hist[bpm] || 0;
      if (!n) continue;
      if (low === null && seen + n > middle) low = bpm;
      if (seen <= middle + 0.5 && seen + n > middle + 0.5) {
        high = bpm;
        break;
      }
      seen += n;
    }
    return Math.round((low + (high === null ? low : high)) / 2);
  }

  function addHist(hist, bpm) { hist[bpm] = (hist[bpm] || 0) + 1; }

  function percentile(hist, count, fraction) {
    if (!count) return null;
    var target = Math.max(0, Math.min(count - 1, Math.round((count - 1) * fraction)));
    var seen = 0;
    for (var bpm = 1; bpm <= MAX_BPM; bpm++) {
      var n = hist[bpm] || 0;
      if (!n) continue;
      if (seen + n > target) return bpm;
      seen += n;
    }
    return null;
  }

  function seconds(value) { return Math.round(Math.max(0, value) * 10) / 10; }

  // Preserve the time span, global extrema and changes of phase. Use the
  // remaining space for local extrema in time order. When a point is
  // discarded its dropout marker belongs to the NEXT retained point.
  function compressTrace(rows) {
    if (rows.length <= MAX_TRACE) return rows;
    var keep = new Set([0,rows.length-1]), min=0, max=0;
    for (var i=1;i<rows.length;i++) {
      if(rows[i][1]<rows[min][1])min=i;
      if(rows[i][1]>rows[max][1])max=i;
    }
    keep.add(min);keep.add(max);
    for (var i=1;i<rows.length && keep.size<480;i++){
      var p=rows[i],prev=rows[i-1];
      if(p[2]!==prev[2]||p[3]!==prev[3]||p[4]){keep.add(i-1);keep.add(i);}
    }
    for(var i=0;i<rows.length;i+=5){
      var a=i,b=i;
      for(var j=i+1;j<Math.min(rows.length,i+5);j++){
        if(rows[j][1]<rows[a][1])a=j;
        if(rows[j][1]>rows[b][1])b=j;
      }
      keep.add(a);keep.add(b);
    }
    var out=[],gap=0;
    rows.forEach(function(row,i){
      gap=gap||row[4];
      if(keep.has(i)){var copy=row.slice();copy[4]=gap;out.push(copy);gap=0;}
    });
    return out;
  }

  function blankStat() {
    return {
      count: 0, min: MAX_BPM, max: 0,
      hist: new Uint32Array(MAX_BPM + 1), coverage: 0,
      lastAt: null, lastInterval: null
    };
  }

  // Range dwell is aggregated by BPM rather than retaining every sample. This
  // keeps whole-session set statistics available without an unbounded log.
  function blankRange() {
    return {samples: 0, min: MAX_BPM, max: 0, coverage: 0,
      lowDwell: new Float64Array(MAX_BPM + 1), highDwell: new Float64Array(MAX_BPM + 1)};
  }

  function statView(stat, baseline) {
    if (!stat || !stat.count) return null;
    var med = median(stat.hist, stat.count);
    return {
      count: stat.count,
      seconds: Math.round(stat.coverage / 100) / 10,
      median: med,
      min: stat.min,
      max: stat.max,
      delta: baseline !== null && stat.count >= MIN_DELTA_COUNT ? med - baseline : null
    };
  }

  function phaseFor(transitions, at) {
    for (var i = transitions.length - 1; i >= 0; i--) {
      if (transitions[i].at <= at) return transitions[i];
    }
    return null;
  }

  function create(startMs) {
    var transitions = [];
    var rounds = new Map();
    var latestFrame = null;
    var latestSample = null;
    var lastSampleAt = null;
    var nextInterval = 1;
    var opening = null;
    var baseline = null;
    var candidate = [];
    // Keep an all-phase observed range for the live readout. It is separate
    // from per-phase statistics so a phase change can never relabel an old
    // sample or make the session range depend on the current phase.
    var sessionStat = blankStat();
    var traceRows = [], traceOrigin = validTime(startMs) ? startMs : null, traceBreak = false;
    var rangeStats = new Map(), rangePrev = null;

    function breakContinuity() {
      candidate.length = 0;
      rounds.forEach(function (set) {
        ['breathing', 'serene', 'return', 'release', 'rest'].forEach(function (phase) {
          set[phase].lastAt = null;
          set[phase].lastInterval = null;
        });
        if (set.returnInhale) {
          set.returnInhale.lastAt = null;
          set.returnInhale.lastInterval = null;
        }
        if (set.finalHold) {
          set.finalHold.lastAt = null;
          set.finalHold.lastInterval = null;
        }
      });
    }

    function pushTransition(at, round, phase, finalHold) {
      var key = phase && PHASES[phase] && round > 0 ? phase + ':' + round + (finalHold ? ':hold' : '') : '';
      if (transitions.length && transitions[transitions.length - 1].key === key) return;
      var row = {
        at: at, round: key ? round : 0, phase: key ? phase : '', finalHold: !!finalHold,
        key: key, id: nextInterval++
      };
      transitions.push(row);
      if (transitions.length > MAX_TRANSITIONS) {
        transitions.splice(0, transitions.length - MAX_TRANSITIONS);
      }
      if (key && opening === null) opening = row.id;
    }

    // Sample at most once per 750 ms for the five-point starting reference.
    // A later stretch of breathing must never become the opening baseline.
    function considerBaseline(at, bpm, interval) {
      if (baseline !== null || interval.id !== opening || interval.phase !== 'breathing') return;
      if (candidate.length) {
        var gap = at - candidate[candidate.length - 1].at;
        if (gap < 750) return;
        if (gap >= STALE_MS) candidate.length = 0;
      }
      candidate.push({at:at, bpm:bpm});
      if (candidate.length === 5) {
        baseline = candidate.map(v => v.bpm).sort((a,b) => a-b)[2];
        candidate.length = 0;
      }
    }

    function frame(atMs, round, phase, finalHold) {
      if (!validTime(atMs) || (latestFrame !== null && atMs < latestFrame)) return false;
      latestFrame = atMs;
      var valid = Number.isInteger(round) && round > 0 && PHASES[phase] === true;
      finalHold = finalHold === true && phase === 'return';
      pushTransition(atMs, valid ? round : 0, valid ? phase : '', finalHold);
      if (valid && traceOrigin===null) traceOrigin=atMs;
      if (!valid) latestSample = null;
      if (!valid) traceBreak = true;
      return true;
    }

    function sample(atMs, bpm) {
      if (!validTime(atMs) || latestFrame === null || atMs > latestFrame ||
          latestFrame - atMs > LATE_MS || (lastSampleAt !== null && atMs <= lastSampleAt)) {
        // A malformed reading still represents a contact/dropout boundary when
        // it is newer than the last accepted reading; do not let the next valid
        // sample silently bridge over it.
        if (validTime(atMs) && (!Number.isInteger(bpm) || bpm < 1 || bpm > MAX_BPM) &&
            (lastSampleAt === null || atMs > lastSampleAt)) traceBreak = true;
        return false;
      }
      if (!Number.isInteger(bpm) || bpm < 1 || bpm > MAX_BPM) {
        lastSampleAt = atMs;
        latestSample = null;
        breakContinuity();
        traceBreak = true;
        return false;
      }
      var interval = phaseFor(transitions, atMs);
      if (!interval || !interval.key || !transitions[transitions.length-1].key) {
        lastSampleAt = atMs;
        latestSample = null;
        breakContinuity();
        traceBreak = true;
        return false;
      }
      if (traceOrigin === null) traceOrigin = interval.at;
      lastSampleAt = atMs;
      var set = rounds.get(interval.round);
      if (!set) {
        if (rounds.size >= MAX_ROUNDS) {
          var oldest = rounds.keys().next().value;
          rounds.delete(oldest);
          rangeStats.delete(oldest);
        }
        set = {
          breathing: blankStat(), serene: blankStat(), 'return': blankStat(),
          returnInhale: blankStat(), finalHold: blankStat(), release: blankStat(), rest: blankStat()
        };
        rounds.set(interval.round, set);
        rangeStats.set(interval.round, blankRange());
      }
      var stat = set[interval.phase];
      addHist(stat.hist, bpm);
      stat.count++;
      stat.min = Math.min(stat.min, bpm);
      stat.max = Math.max(stat.max, bpm);
      addHist(sessionStat.hist, bpm);
      sessionStat.count++;
      sessionStat.min = Math.min(sessionStat.min, bpm);
      sessionStat.max = Math.max(sessionStat.max, bpm);

      var currentRange = rangeStats.get(interval.round);
      currentRange.samples++;
      currentRange.min = Math.min(currentRange.min, bpm);
      currentRange.max = Math.max(currentRange.max, bpm);
      if (rangePrev && !traceBreak && rangePrev.round === interval.round &&
          rangePrev.id === interval.id) {
        var rangeGap = (atMs - rangePrev.at) / 1000;
        if (rangeGap > 0 && rangeGap <= 2.5) {
          currentRange.coverage += rangeGap;
          var lowLimit = Math.max(rangePrev.bpm, bpm);
          for (var low = lowLimit; low <= MAX_BPM; low++) currentRange.lowDwell[low] += rangeGap;
          var highLimit = Math.min(rangePrev.bpm, bpm);
          for (var high = 1; high <= highLimit; high++) currentRange.highDwell[high] += rangeGap;
        }
      }
      if (stat.lastAt !== null && stat.lastInterval === interval.id) {
        var gap = atMs - stat.lastAt;
        if (gap > 0 && gap <= 2500 && !traceBreak) stat.coverage += gap;
      }
      stat.lastAt = atMs;
      stat.lastInterval = interval.id;
      if (interval.phase === 'return' && !interval.finalHold) {
        var inhale = set.returnInhale;
        addHist(inhale.hist, bpm);
        inhale.count++;
        inhale.min = Math.min(inhale.min, bpm);
        inhale.max = Math.max(inhale.max, bpm);
        if (inhale.lastAt !== null && inhale.lastInterval === interval.id) {
          var inhaleGap = atMs - inhale.lastAt;
          if (inhaleGap > 0 && inhaleGap <= 2500 && !traceBreak) inhale.coverage += inhaleGap;
        }
        inhale.lastAt = atMs;
        inhale.lastInterval = interval.id;
      }
      if (interval.finalHold) {
        var hold = set.finalHold;
        addHist(hold.hist, bpm); hold.count++;
        hold.min = Math.min(hold.min, bpm); hold.max = Math.max(hold.max, bpm);
        if (hold.lastAt !== null && hold.lastInterval === interval.id) {
          var holdGap = atMs - hold.lastAt;
          if (holdGap > 0 && holdGap <= 2500 && !traceBreak) hold.coverage += holdGap;
        }
        hold.lastAt = atMs; hold.lastInterval = interval.id;
      }
      latestSample = {at: atMs, bpm: bpm, phase: interval.phase, intervalId: interval.id};
      var wasBreak = traceBreak || (rangePrev && atMs-rangePrev.at>2500);
      var elapsed = (atMs - traceOrigin) / 1000;
      var kind = interval.phase === 'rest' ? 5 : interval.phase === 'release' ? 4 :
        interval.finalHold ? 3 : interval.phase === 'return' ? 2 : interval.phase === 'serene' ? 1 : 0;
      traceRows = compressTrace(traceRows.concat([[seconds(elapsed), bpm, interval.round, kind, wasBreak ? 1 : 0]]));
      traceBreak = false;
      rangePrev = {at: atMs, bpm: bpm, round: interval.round, id: interval.id};
      considerBaseline(atMs, bpm, interval);
      return true;
    }

    function live(nowMs, splitReturn) {
      if (!latestSample || !validTime(nowMs) || nowMs < latestSample.at ||
          nowMs - latestSample.at >= STALE_MS) return null;
      // A frame can announce a new phase before the next BLE sample arrives.
      // Do not display the previous phase's heart rate under the new label.
      var current = phaseFor(transitions, latestFrame);
      if (!current || !current.key || current.id !== latestSample.intervalId) return null;
      var set = rounds.get(current.round);
      var stat = !splitReturn ? set && set[current.phase] : set && (current.finalHold ? set.finalHold :
        current.phase === 'return' ? set.returnInhale : set[current.phase]);
      if (!stat || !stat.count) return null;
      return {
        bpm: latestSample.bpm,
        delta: baseline === null ? null : latestSample.bpm - baseline,
        at: latestSample.at,
        phase: splitReturn && current.finalHold ? 'hold' : latestSample.phase,
        min: stat.min,
        max: stat.max,
        count: stat.count,
        phaseMin: stat.min,
        phaseMax: stat.max,
        phaseCount: stat.count,
        sessionMin: sessionStat.min,
        sessionMax: sessionStat.max,
        sessionCount: sessionStat.count
      };
    }

    function rangeView(round, common) {
      var range = rangeStats.get(round);
      if (!range || !range.samples) return null;
      var min = range.min, max = range.max, coverage = range.coverage;
      var lowSeconds = 0, highSeconds = 0;
      if (common) {
        lowSeconds = range.lowDwell[common.low] || 0;
        highSeconds = range.highDwell[common.high] || 0;
      }
      return {
        min: min, max: max || null,
        lowSeconds: common ? seconds(lowSeconds) : null,
        highSeconds: common ? seconds(highSeconds) : null,
        seconds: seconds(coverage)
      };
    }

    function summary() {
      if (!rounds.size) return null;
      var common = sessionStat.count >= 5 ? {
        low: percentile(sessionStat.hist, sessionStat.count, .1),
        high: percentile(sessionStat.hist, sessionStat.count, .9)
      } : null;
      if (common && common.low >= common.high) common = null;
      var sets = [];
      rounds.forEach(function (set, round) {
        var view = {
          round: round,
          breathing: statView(set.breathing, baseline),
          serene: statView(set.serene, baseline),
          'return': statView(set['return'], baseline),
          returnInhale: statView(set.returnInhale, baseline),
          finalHold: statView(set.finalHold, baseline),
          range: rangeView(round, common)
        };
        if (set.release.count) view.release=statView(set.release, baseline);
        if (set.rest.count) view.rest=statView(set.rest, baseline);
        if (view.breathing || view.serene || view['return'] || view.release || view.rest) sets.push(view);
      });
      return sets.length ? {baseline: baseline, bands: common, sets: sets} : null;
    }

    function trace() { return traceRows.map(function(row){return row.slice();}); }
    return {frame: frame, sample: sample, live: live, summary: summary, trace: trace};
  }

  return {create: create};
}));
