const test = require('node:test');
const assert = require('node:assert/strict');
const {createBreathPhases} = require('../public/breath-phases.js');
const {createBreathRounds} = require('../public/breath-rounds.js');

// A sound: [start, seconds, kind]. An exhale blows on the microphone: louder, more rumble, less hiss.
const SHAPES = {
  in: {level: .03, low: .004, high: .012},
  out: {level: .05, low: .06, high: .004},
  same: {level: .04, low: .01, high: .01}
};
function run(phases, sounds, to, hooks = {}) {
  let counts = 0; const labels = []; let last = null;
  for (let t = 0; t <= to + 1e-9; t += .02) {
    const s = sounds.find(x => t >= x[0] && t < x[0] + x[1]);
    // A rounded envelope with a little wobble, like a real breath.
    const shape = s && SHAPES[s[2]], k = s ? Math.sin(Math.PI * Math.min(1, Math.max(0, (t - s[0]) / s[1]))) ** .5 * (1 + .08 * Math.sin(t * 40)) : 0;
    const frame = {on: .01, off: .006, level: s ? shape.level * k : .002, low: s ? shape.low * k : .001, high: s ? shape.high * k : .001};
    last = phases.update(t, frame);
    if (last.count) counts++;
    if (last.confirmed) labels.push(last.label);
    hooks.each?.(t, last);
  }
  return {counts, labels, last};
}
const cycle = (n, period, parts, from = 1) => Array.from({length: n}, (_, i) => parts.map(p => [from + i * period + p[0], p[1], p[2]])).flat();

test('an inhale and its exhale are one breath, each measured', () => {
  const phases = createBreathPhases();
  const {counts, labels, last} = run(phases, cycle(12, 3.2, [[0, 1.4, 'in'], [1.6, 1.2, 'out']]), 40);
  assert.equal(counts, 12);
  assert.deepEqual(labels.slice(0, 4), ['in', 'out', 'in', 'out']);
  assert.equal(phases.read().mode, 'learned');
  assert(Math.abs(last.breath.inhale - 1.4) < .25, 'inhale length ' + last.breath.inhale);
  assert(Math.abs(last.breath.exhale - 1.2) < .25, 'exhale length ' + last.breath.exhale);
  assert(last.breath.top < .6);
});

test('a long hold at the top and a slow release in two parts stay one breath', () => {
  const phases = createBreathPhases();
  const warm = cycle(8, 3, [[0, 1.3, 'in'], [1.5, 1.1, 'out']]);
  const {counts, last} = run(phases, [...warm, [26, 1.5, 'in'], [30.5, 1.2, 'out'], [32.3, 1.0, 'out']], 35);
  assert.equal(counts, 9);
  assert(Math.abs(last.breath.top - 3) < .4, 'top hold ' + last.breath.top);
  assert(last.breath.exhale > 2.4, 'both parts of the release are one exhale: ' + last.breath.exhale);
});

test('once learned, a missed inhale or a missed exhale does not shift the count', () => {
  const phases = createBreathPhases();
  const warm = cycle(8, 3, [[0, 1.3, 'in'], [1.5, 1.1, 'out']]);
  // Two breaths with a silent exhale, then two with a silent inhale.
  const odd = [[25, 1.3, 'in'], [28, 1.3, 'in'], [31, 1.3, 'in'], [32.5, 1, 'out'], [35.5, 1, 'out'], [38.5, 1, 'out']];
  assert.equal(run(phases, [...warm, ...odd], 41).counts, 8 + 5);
});

test('when only one sound per breath is audible, each sound is a breath', () => {
  const phases = createBreathPhases();
  const {counts} = run(phases, cycle(14, 3.4, [[0, 1.3, 'same']]), 50);
  assert(counts >= 11 && counts <= 14, 'counted ' + counts);
  assert.equal(phases.read().mode, 'single');
  assert.equal(run(createBreathPhases({hear: 'single'}), cycle(10, 3.4, [[0, 1.3, 'same']]), 36).counts, 10);
});

test('alike inhales and exhales still pair by alternation', () => {
  const phases = createBreathPhases();
  assert.equal(run(phases, cycle(10, 3, [[0, 1.3, 'same'], [1.5, 1.2, 'same']]), 32).counts, 10);
});

test('the round teaches which sound is the inhale when the guess is wrong', () => {
  // Here the inhale is the loud rumbling one, against the built-in guess.
  const phases = createBreathPhases();
  phases.anchorNext('in');
  const sounds = cycle(10, 3, [[0, 1.3, 'out'], [1.5, 1.1, 'in']]);
  const {labels, counts} = run(phases, sounds, 31);
  phases.anchorLast('out');
  assert.equal(counts, 10);
  assert.equal(phases.read().inhaleLow, false);
  assert.deepEqual(labels.slice(-2), ['in', 'out']);
});

test('clicks are ignored, and the breath let go after the inhale hold is not counted', () => {
  const phases = createBreathPhases();
  const out = run(phases, [[1, .1, 'out'], [2, .12, 'in'], ...cycle(7, 3, [[0, 1.3, 'in'], [1.5, 1.1, 'out']], 4)], 25.5);
  assert.equal(out.counts, 7);
  phases.newRound(); phases.expectRelease(25.5);
  const next = run(phases, [[26, 1.6, 'out'], ...cycle(3, 3, [[0, 1.3, 'in'], [1.5, 1.1, 'out']], 29)], 38);
  assert.equal(next.counts, 3);
  assert.equal(next.labels[0], 'release');
});

test('with the rounds: breaths count once, the hold starts from the last sound and ends on the breath in', () => {
  const phases = createBreathPhases(), rounds = createBreathRounds({minInterval: 0, settle: 0});
  const sounds = [...cycle(10, 3, [[0, 1.3, 'in'], [1.5, 1.1, 'out']]), [61, 1.8, 'in']];   // last exhale ends at 30.6
  const seen = []; let snap;
  run(phases, sounds, 70, {each(t, e) {
    snap = rounds.update(t, {count: e.count, sound: e.active, onset: e.confirmed});
    for (const event of snap.events) seen.push([event, +t.toFixed(1)]);
    if (snap.phase === 'hold' && snap.held >= 8) phases.anchorNext('in');
  }});
  assert.deepEqual(seen.map(e => e[0]), ['hold-start', 'hold-end']);
  assert.equal(snap.holds.length, 0); assert.equal(snap.breaths, 10);
  assert(Math.abs(snap.lastHold - (61.25 - 30.6)) < .5, 'hold ' + snap.lastHold);
});
