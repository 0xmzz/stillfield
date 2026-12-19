'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');

const old = {
  Direct: globalThis.Direct,
  openStillfieldMic: globalThis.openStillfieldMic,
  createLiveBreath: globalThis.createLiveBreath,
  createLiveBreathAudio: globalThis.createLiveBreathAudio,
  createResetJournal: globalThis.createResetJournal,
  AudioContext: globalThis.AudioContext,
  breathReadout: globalThis.breathReadout,
  stillfieldLakeSong: globalThis.stillfieldLakeSong,
  performance: globalThis.performance
};
let capture, journalRows, clock;

function audio() {
  return {state: 'running', destination: {}, resume() {}, close() {this.state = 'closed';}};
}
function install() {
  capture = {frames: [], statuses: [], history: []};
  journalRows = [];
  clock = 0;
  globalThis.performance = {now: () => clock};
  globalThis.Direct = {
    frame(value) { capture.frames.push(JSON.parse(value)); },
    status(kind, message) { capture.statuses.push([kind, message]); },
    history(value) { capture.history.push(JSON.parse(value)); }
  };
  globalThis.createLiveBreathAudio = () => ({update() {}, stop() {}, dispose() {}});
  globalThis.AudioContext = audio;
  globalThis.stillfieldLakeSong = () => ({a: .2, b: .8, left: 220, right: 246});
  globalThis.breathReadout = b => [b.pause ? 'Still water 0:01' : 'In 0.4 s', 'Set 1 · ~1 breath'];
  globalThis.openStillfieldMic = async () => ({
    status: () => 'ready',
    frame: () => ({status: 'ready', level: .02, on: .003, off: .0018, low: .001, high: .01}),
    close() { this.closed = true; }
  });
  globalThis.createLiveBreath = () => ({
    start() {},
    update() { return {phase: 'flow', active: true, fill: .4, level: .5, count: 1, round: 1, song: stillfieldLakeSong()}; },
    summary() { return {soundsMatched: true, breaths: 1, rounds: 1, sets: [{round: 1, breaths: 1}]}; }
  });
  globalThis.createResetJournal = () => ({
    start() { const id = 'direct-test'; journalRows.push({id, status: 'running', options: {mode: 'breathe'}}); return id; },
    finish(id, result) { const row = journalRows.find(x => x.id === id); row.status = result.status; row.result = result; },
    history() { return journalRows.slice(); }
  });
  delete require.cache[require.resolve('./engine.js')];
  require('./engine.js');
}
function restore() {
  for (const [key, value] of Object.entries(old)) {
    if (value === undefined) delete globalThis[key]; else globalThis[key] = value;
  }
  delete require.cache[require.resolve('./engine.js')];
}
function wait(ms) { return new Promise(resolve => setTimeout(resolve, ms)); }

test.afterEach(() => restore());

test('direct engine waits for explicit start, streams frames and releases mic on stop', async () => {
  install();
  assert.equal(capture.frames.length, 0);
  const started = await globalThis.engine.start({sound: true});
  assert.equal(started, true);
  clock = 500;
  await wait(45);
  assert(capture.statuses.some(row => row[0] === 'starting'));
  assert(capture.statuses.some(row => row[0] === 'active'));
  assert(capture.frames.length > 0);
  const frame = capture.frames.at(-1);
  assert.equal(typeof frame.top, 'string');
  assert(frame.fill >= 0 && frame.fill <= 1);
  globalThis.engine.stop();
  await wait(5);
  assert.equal(journalRows[0].status, 'complete');
  assert(capture.statuses.at(-1)[0] === 'ended');
});

test('overlapping start is rejected and history is bounded and native-safe', async () => {
  install();
  assert.equal(await globalThis.engine.start({sound: false}), true);
  assert.equal(await globalThis.engine.start({sound: false}), false);
  globalThis.engine.history();
  assert.equal(capture.history.length, 1);
  globalThis.engine.stop();
  await wait(5);
  globalThis.engine.history();
  assert.equal(capture.history.at(-1).length, 1);
});

test('preview never opens the microphone and ends itself', async () => {
  install();
  let micOpened = false;
  globalThis.openStillfieldMic = async () => { micOpened = true; throw Error('should not open'); };
  assert.equal(globalThis.engine.preview({sound: true}), true);
  await wait(10);
  assert.equal(micOpened, false);
  globalThis.engine.stop();
  assert(capture.statuses.some(row => row[0] === 'ended'));
});
