const test = require('node:test');
const assert = require('node:assert/strict');
const {createBreathRounds} = require('../public/breath-rounds.js');

// Drive the machine at 20 Hz with breath sounds at the given times.
function play(rounds, from, to, cues = []) {
  const seen = [];
  let last = null;
  for (let t = from; t <= to + 1e-9; t += .05) {
    const cue = cues.some(c => Math.abs(c - t) < .025);
    last = rounds.update(t, cue);
    for (const event of last.events) seen.push([event, +t.toFixed(2)]);
  }
  return {seen, last};
}

test('a full round runs hands-free: breaths, silence as the hold, one breath in, fifteen seconds', () => {
  const rounds = createBreathRounds();
  const breaths = Array.from({length: 10}, (_, i) => 1 + i * 2.5);   // last at 23.5
  let {seen, last} = play(rounds, 0, 27.9, breaths);
  assert.equal(last.phase, 'breathe'); assert.equal(last.breaths, 10);
  ({seen, last} = play(rounds, 27.95, 60));
  assert.deepEqual(seen.map(e => e[0]), ['hold-start']);
  assert.equal(last.phase, 'hold');
  assert(Math.abs(last.held - (60 - 23.5)) < .1, 'the hold is timed from the last breath sound');
  ({seen, last} = play(rounds, 60.05, 70, [65]));
  assert.deepEqual(seen.map(e => e[0]), ['hold-end']);
  assert(Math.abs(last.lastHold - 41.5) < .1);
  assert.equal(last.phase, 'recover'); assert(Math.abs(last.remaining - 10) < .1);
  ({seen, last} = play(rounds, 70.05, 81, [72, 76]));
  assert.deepEqual(seen.map(e => e[0]), ['round-end'], 'sounds during the recovery hold are ignored');
  assert.equal(last.round, 2); assert.equal(last.breaths, 0); assert.equal(last.phase, 'breathe');
  assert.deepEqual(last.holds.map(h => [h.round, h.breaths, Math.round(h.hold * 2) / 2]), [[1, 10, 41.5]]);
});

test('inhale and exhale heard separately still count one breath', () => {
  const rounds = createBreathRounds();
  const cues = [];
  for (let i = 0; i < 8; i++) { cues.push(1 + i * 2.6); cues.push(1 + i * 2.6 + 1.2); }
  assert.equal(play(rounds, 0, 22, cues).last.breaths, 8);
});

test('a short pause is not a hold, and the release after recovery is not a breath', () => {
  const rounds = createBreathRounds();
  let {seen, last} = play(rounds, 0, 20, [1, 3.5, 6, 8.5, 14.5, 17]);
  assert.deepEqual(seen.map(e => e[0]), ['hold-start', 'hold-cancel']);
  assert.equal(last.phase, 'breathe'); assert.equal(last.breaths, 6, 'the breath that ended the pause is counted');
  ({seen, last} = play(rounds, 20.05, 54.9, [40]));
  assert.equal(last.phase, 'recover');
  ({last} = play(rounds, 54.95, 57.4, [56]));
  assert.equal(last.round, 2); assert.equal(last.breaths, 0, 'the exhale right after recovery is ignored');
});

test('too few breaths never start a hold, a manual hold works, and an idle session ends itself', () => {
  const rounds = createBreathRounds();
  let {seen, last} = play(rounds, 0, 30, [1, 4]);
  assert.equal(last.phase, 'breathe'); assert.deepEqual(seen, []);
  assert.equal(rounds.forceHold(30), true);
  ({seen, last} = play(rounds, 30.05, 45, [44]));
  assert.equal(last.phase, 'recover'); assert(Math.abs(last.lastHold - 14) < .1);
  ({seen, last} = play(rounds, 45.05, 140));
  assert.deepEqual(seen.map(e => e[0]), ['round-end', 'finish']);
  assert.equal(last.phase, 'done');
});
