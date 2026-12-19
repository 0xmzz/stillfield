'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const Pulse = require('./pulse.js');

function run() { return Pulse.create(); }

test('only the opening breathing interval can establish a starting reference', () => {
  const p = run();
  for(let i=0;i<4;i++){p.frame(i*1000,1,'breathing');p.sample(i*1000,61);}
  p.frame(4100,1,'serene');p.sample(4100,56);
  for(let i=6;i<13;i++){p.frame(i*1000,1,'breathing');p.sample(i*1000,71);}
  assert.equal(p.summary().baseline,null);
  const q = run();
  for(let i=0;i<7;i++){
    q.frame(i*1000,1,'breathing');q.sample(i*1000,i===3?0:72);
  }
  assert.equal(q.summary().baseline,null);
  assert.equal(q.summary().sets[0].breathing.seconds,4);
});

test('baseline and phase attribution', () => {
  const p = run();
  [60, 61, 62, 63, 64].forEach((bpm, i) => {
    p.frame(i * 1000, 1, 'breathing');
    assert.equal(p.sample(i * 1000, bpm), true);
  });
  p.frame(6000, 1, 'serene'); p.sample(6000, 70);
  p.frame(7000, 1, 'serene'); p.sample(7000, 71);
  p.frame(8000, 1, 'serene'); p.sample(8000, 72);
  p.frame(9000, 1, 'return'); p.sample(9000, 80);
  p.frame(10000, 1, 'return'); p.sample(10000, 81);
  p.frame(11000, 1, 'return'); p.sample(11000, 82);
  const summary = p.summary();
  assert.equal(summary.baseline, 62);
  assert.equal(summary.sets[0].breathing.delta, 0);
  assert.equal(summary.sets[0].serene.delta, 9);
  assert.equal(summary.sets[0].return.delta, 19);
  assert.equal(summary.sets[0].serene.seconds, 2);
  assert.deepEqual(p.live(11000), {bpm: 82, delta: 20, at: 11000, phase: 'return',
    min: 80, max: 82, count: 3, phaseMin: 80, phaseMax: 82, phaseCount: 3,
    sessionMin: 60, sessionMax: 82, sessionCount: 11});
});

test('live range belongs to the current phase and goes blank during a phase transition', () => {
  const p = run();
  p.frame(0, 1, 'breathing'); p.sample(0, 60);
  p.frame(1000, 1, 'breathing'); p.sample(1000, 64);
  assert.deepEqual(p.live(1000), {bpm:64,delta:null,at:1000,phase:'breathing',
    min:60,max:64,count:2,phaseMin:60,phaseMax:64,phaseCount:2,
    sessionMin:60,sessionMax:64,sessionCount:2});
  p.frame(2000, 1, 'serene');
  assert.equal(p.live(2000), null);
  p.sample(2000, 70);
  assert.deepEqual(p.live(2000), {bpm:70,delta:null,at:2000,phase:'serene',
    min:70,max:70,count:1,phaseMin:70,phaseMax:70,phaseCount:1,
    sessionMin:60,sessionMax:70,sessionCount:3});
});

test('rejects malformed, duplicate, out-of-order, future and stale readings', () => {
  const p = run();
  p.frame(5000, 1, 'breathing');
  assert.equal(p.sample(5001, 60), false);
  assert.equal(p.sample(5000, 60), true);
  assert.equal(p.sample(5000, 61), false);
  assert.equal(p.sample(4999, 62), false);
  assert.equal(p.sample(5001, 0), false);
  assert.equal(p.sample(5002, 241), false);
  p.frame(12000, 1, 'breathing');
  assert.equal(p.sample(6000, 60), false);
  assert.equal(p.live(10000), null);
});

test('contact, unassigned, phase and round transitions break coverage', () => {
  const p = run();
  p.frame(0, 1, 'breathing'); p.sample(0, 60);
  p.frame(1000, 1, 'breathing'); p.sample(1000, 61);
  p.sample(2000, 0);
  p.frame(3000, 1, '');
  p.frame(4000, 1, 'serene'); p.sample(4000, 70);
  p.frame(5000, 1, 'serene'); p.sample(5000, 71);
  p.frame(6000, 2, 'breathing'); p.sample(6000, 80);
  p.frame(7000, 2, 'breathing'); p.sample(7000, 81);
  const summary = p.summary();
  assert.equal(summary.sets.length, 2);
  assert.equal(summary.sets[0].breathing.seconds, 1);
  assert.equal(summary.sets[0].serene.seconds, 1);
  assert.equal(summary.sets[1].breathing.seconds, 1);
  assert.equal(summary.sets[0].serene.delta, null);
});

test('short phases remain visible but have no unstable delta', () => {
  const p = run();
  p.frame(0, 1, 'breathing'); p.sample(0, 60);
  p.frame(1000, 1, 'serene'); p.sample(1000, 80);
  assert.equal(p.summary().sets[0].serene.count, 1);
  assert.equal(p.summary().sets[0].serene.delta, null);
});

test('incomplete baseline stays null and every run starts empty', () => {
  const p = run();
  p.frame(0, 1, 'breathing'); p.sample(0, 60); p.sample(1000, 61);
  p.frame(2000, 1, 'serene'); p.sample(2000, 75);
  assert.equal(p.summary().baseline, null);
  assert.equal(run().summary(), null);
});

test('disabled frames do not close future baseline, and bad samples clear live state', () => {
  const p = run();
  p.frame(0, 0, '');
  p.frame(1000, 1, 'breathing'); p.sample(1000, 60);
  p.frame(2000, 1, 'breathing'); p.sample(2000, 61);
  p.frame(3000, 1, 'breathing'); p.sample(3000, 62);
  p.frame(4000, 1, 'breathing'); p.sample(4000, 63);
  p.frame(5000, 1, 'breathing'); p.sample(5000, 64);
  assert.equal(p.summary().baseline, 62);
  p.frame(6500, 1, 'breathing');
  assert.equal(p.sample(6500, 241), false);
  assert.equal(p.live(6500), null);
  p.frame(7000, 1, 'breathing'); p.sample(7000, 66);
  assert.equal(p.summary().sets[0].breathing.seconds, 4);
});

test('trace starts at the first valid frame, marks gaps, and separates the final hold', () => {
  const p = run();
  p.frame(1000, 1, 'breathing'); p.sample(1000, 70);
  p.frame(2000, 1, 'breathing'); p.sample(2000, 72);
  p.frame(3000, 1, 'serene'); p.sample(3000, 65);
  p.sample(3500, 0);
  p.frame(4000, 1, 'return'); p.sample(4000, 82);
  p.frame(5000, 1, 'return', true); p.sample(5000, 85);
  assert.deepEqual(p.trace(), [
    [0,70,1,0,0],[1,72,1,0,0],[2,65,1,1,0],
    [3,82,1,2,1],[4,85,1,3,0]
  ]);
  const summary=p.summary();
  assert.equal(summary.sets[0].finalHold.count,1);
  assert.equal(summary.sets[0].finalHold.max,85);
  assert.equal(summary.sets[0].returnInhale.count,1);
  assert.equal(summary.sets[0].returnInhale.max,82);
  assert.equal(summary.sets[0].range.min,65);
  assert.equal(summary.sets[0].range.max,85);
});

test('common bands and dwell use one session-wide envelope and never bridge a phase or dropout', () => {
  const p = run();
  const values=[60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79];
  values.forEach((bpm,i)=>{p.frame(i*1000,1,'breathing');p.sample(i*1000,bpm);});
  p.frame(20000,1,'serene');p.sample(20000,70);
  p.sample(21000,0);
  p.frame(22000,1,'serene');p.sample(22000,71);
  const s=p.summary(),set=s.sets[0];
  assert.deepEqual(s.bands,{low:62,high:77});
  assert.equal(set.range.min,60);assert.equal(set.range.max,79);
  assert.equal(set.range.lowSeconds,2);
  assert.equal(set.range.highSeconds,2);
  // The missing sample and phase transition each break continuity.
  assert.equal(set.range.seconds,19);
});

test('timeline is bounded and retains extrema from long sessions', () => {
  const p = run();
  for(let i=0;i<2200;i++){
    const bpm=i===777?180:i===1777?42:60+(i%40);
    p.frame(i*1000,1,'breathing');p.sample(i*1000,bpm);
  }
  const rows=p.trace();
  assert(rows.length<=1600);
  assert(rows.some(row=>row[1]===180));
  assert(rows.some(row=>row[1]===42));
  assert.equal(rows[0][0],0);
  assert.equal(rows.at(-1)[0],2199);
});
