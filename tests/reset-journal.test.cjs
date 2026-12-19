const test = require('node:test');
const assert = require('node:assert/strict');
const createResetJournal = require('../public/reset-journal.js');

function harness(initial) {
  let state = initial ? structuredClone(initial) : null;
  const storage = {read: () => structuredClone(state), write: value => { state = structuredClone(value); }};
  return {api: createResetJournal({storage}), state: () => state};
}

test('reset records are separate, bookmarkable and rateable', () => {
  const h = harness();
  const id = h.api.start({sound: true, duration: 90});
  assert.deepEqual(h.api.refresh().active.options, {
    kind: 'xr', nightMode: 'auto', sceneVersion: 1, sound: true, seed: 724531, duration: 90
  });
  assert.equal(h.api.mark(id, 'impact', 4.2), true);
  const finished = h.api.finish(id, {status: 'complete', stage: 'dawn', elapsed: 90});
  assert.equal(finished.kind, 'reset');
  assert.equal(finished.sound, true);
  assert.equal(finished.marks.length, 1);
  const rated = h.api.rate(id, {strength: 4, comfort: 'comfortable', again: true});
  assert.deepEqual(rated.rating, {strength: 4, comfort: 'comfortable', again: true, at: rated.rating.at});
  assert.equal(h.api.history()[0].id, id);
});

test('invalid status and rating leave the reset record unchanged', () => {
  const h = harness();
  const id = h.api.start();
  assert.throws(() => h.api.finish(id, {status: 'unknown'}), error => error.code === 'STATUS');
  assert.throws(() => h.api.rate(id, {strength: 4, comfort: 'comfortable', again: true}), error => error.code === 'PENDING');
  h.api.finish(id, {status: 'stopped', elapsed: 3});
  assert.throws(() => h.api.rate(id, {strength: 4, comfort: 'comfortable', again: true}), error => error.code === 'PENDING');
  assert.equal(h.api.history()[0].rating, null);
});

test('a storage failure is exposed while the current session remains available in memory', () => {
  const api = createResetJournal({storage: {read: () => null, write: () => { throw new Error('quota'); }}});
  const id = api.start();
  assert.equal(typeof id, 'string');
  assert.equal(api.refresh().storageAvailable, false);
  assert.equal(api.refresh().active.id, id);
  assert.equal(api.mark(id, 'impact', 3), false);
  assert.equal(api.history()[0].marks.length, 1);
});

test('two instances append records without clobbering one another', () => {
  let state = null;
  const storage = {read: () => structuredClone(state), write: value => { state = structuredClone(value); }};
  const first = createResetJournal({storage});
  const second = createResetJournal({storage});
  const firstId = first.start({kind: 'xr'});
  const secondId = second.start({kind: 'flat', nightMode: 'warm'});
  assert.notEqual(firstId, secondId);
  assert.deepEqual(new Set(first.history().map(record => record.id)), new Set([firstId, secondId]));
  assert.equal(second.history().find(record => record.id === secondId).options.kind, 'flat');
});

test('meditation compares rated five-minute practices with the same sound, view and unchanged display', () => {
  const {api}=harness();
  const setup={kind:'xr',nightMode:'red',sound:true};
  function session(changes,calm,mixed=false){
    const id=api.start({...setup,meditation:true,...changes});
    api.finish(id,{status:'complete',elapsed:300,timing:{displayChanges:mixed?[{mode:'standard'}]:[]}});
    if (calm) api.rate(id,{strength:4,comfort:calm==='less'?'uncomfortable':'comfortable',calm});
    return id;
  }
  const id=session({guided:true},'more');
  assert.equal(api.history().find(r=>r.id===id).options.duration,300);
  assert.throws(()=>session({guided:true},'invalid'),e=>e.code==='RATING');
  session({guided:false},'same');
  session({guided:true},'less');
  session({guided:true,sound:false},'more');
  session({nightMode:'standard'},'more');
  session({kind:'flat'},'more');
  session({},'more',true);
  session({},null);
  assert.deepEqual(api.compare(setup),{
    free:{total:1,calmer:0,comfortable:1},guided:{total:2,calmer:1,comfortable:1}
  });
});

test('a failed write keeps the latest in-memory record instead of rereading stale storage', () => {
  let state = null;
  let fail = false;
  const storage = {read: () => structuredClone(state), write: value => { if (fail) throw new Error('quota'); state = structuredClone(value); }};
  const api = createResetJournal({storage});
  const id = api.start();
  fail = true;
  assert.equal(api.mark(id, 'impact', 4), false);
  assert.equal(api.history().find(record => record.id === id).marks.length, 1);
  assert.equal(api.finish(id, {status: 'complete', elapsed: 90}).result.elapsed, 90);
});
