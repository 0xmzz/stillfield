(function (root, factory) {
  'use strict';
  if (typeof module === 'object' && module.exports) module.exports = factory();
  else if (root) root.createResetJournal = factory(root);
}(typeof globalThis !== 'undefined' ? globalThis : this, function (host) {
  'use strict';

  /* Reset is a short, deliberately separate probe. Native records are one
     key each, so two tabs can append without overwriting an index owned by the
     other. */
  var VERSION = 1;
  var KEY = 'stillfield-reset-journal-v1';
  var RECORD_PREFIX = KEY + '.record.';
  var statuses = ['complete', 'stopped', 'interrupted', 'discomfort'];
  var tabId = 'reset-tab-' + Date.now().toString(36) + '-' + Math.random().toString(36).slice(2);

  function clone(value) { return value == null ? value : JSON.parse(JSON.stringify(value)); }
  function finite(value) { return typeof value === 'number' && isFinite(value); }
  function text(value, max) { return typeof value === 'string' ? value.trim().slice(0, max || 160) : ''; }
  function stateInitial() { return {version: VERSION, records: [], activeId: null, updatedAt: Date.now()}; }

  function createJournal(options) {
    options = options || {};
    var storage = options.storage || null;
    var nativeStore = null;
    var storageAvailable = true;
    var memory = stateInitial();
    var instanceActiveId = null;

    if (!storage) {
      try {
        nativeStore = host && host.localStorage;
        var probe = KEY + '-probe';
        nativeStore.setItem(probe, '1');
        nativeStore.removeItem(probe);
      } catch (_) { nativeStore = null; storageAvailable = false; }
    }
    function validState(value) { return !!value && value.version === VERSION && Array.isArray(value.records); }
    function readNative() {
      var records = [];
      if (!nativeStore) return stateInitial();
      for (var i = 0; i < nativeStore.length; i++) {
        var key = nativeStore.key(i);
        if (!key || key.indexOf(RECORD_PREFIX) !== 0) continue;
        try {
          var record = JSON.parse(nativeStore.getItem(key));
          if (record && record.version === VERSION && record.kind === 'reset' && key === RECORD_PREFIX + record.id) records.push(record);
        } catch (_) { storageAvailable = false; }
      }
      return {version: VERSION, records: records, activeId: null, updatedAt: Date.now()};
    }
    function readStored() {
      if (!storageAvailable) return clone(memory);
      var value = null;
      try { value = storage ? storage.read() : readNative(); }
      catch (_) { storageAvailable = false; return clone(memory); }
      if (!validState(value)) return clone(memory);
      memory = clone(value);
      return value;
    }
    function persist(state, record) {
      state.updatedAt = Date.now();
      memory = clone(state);
      try {
        if (storage) storage.write(clone(state));
        else if (nativeStore && record) nativeStore.setItem(RECORD_PREFIX + record.id, JSON.stringify(record));
        else return false;
        return true;
      } catch (_) { storageAvailable = false; return false; }
    }
    function byId(state, id) { return state.records.find(function (record) { return record.id === id; }) || null; }
    function makeId() { return 'reset-' + Date.now().toString(36) + '-' + Math.random().toString(36).slice(2); }
    function normalizedKind(kind) { return kind === 'flat' ? 'flat' : 'xr'; }

    function start(input) {
      input = input || {};
      var state = readStored();
      var active = instanceActiveId ? byId(state, instanceActiveId) : null;
      if (active && active.status === 'running') { var activeError = new Error('A Reset session is already open.'); activeError.code = 'ACTIVE'; throw activeError; }
      var now = Date.now(), sound = input.sound !== false;
      var record = {
        id: makeId(), version: VERSION, kind: 'reset', status: 'running', owner: tabId,
        startedAt: now, finishedAt: null, sound: sound,
        options: {kind: normalizedKind(input.kind), nightMode: text(input.nightMode, 16) || 'auto', sceneVersion: 1,
          sound: sound, seed: finite(input.seed) ? input.seed : 724531,
          duration: finite(input.duration) ? Math.max(0, input.duration) : 90},
        marks: [], result: null, rating: null
      };
      if (input.live === true) {
        Object.assign(record.options,{mode:'breathe',duration:0,headphones:!!input.headphones,binaural:!!(input.binaural&&input.headphones&&sound),
          side:['left','right'].includes(input.side)?input.side:null,hear:input.hear==='single'?'single':'both'});
        if(input.score){
          record.options.score=input.direct&&input.score==='waves'?'waves':input.score==='classic'?'classic':'homecoming';
          if(input.direct)record.options.reverseDirections=!!input.reverseDirections;
          if(Number.isInteger(input.scoreSeed))record.options.scoreSeed=input.scoreSeed>>>0;
          if(/^\d{5}$/.test(input.mixCode))record.options.mixCode=input.mixCode;
        }
      } else if (input.nightfall === true) {
        record.options.mode = 'nightfall';
        record.options.hands = input.hands === true;
        record.options.duration = 360;
      } else if (input.meditation === true) {
        record.options.meditation = true;
        record.options.guided = input.guided === true;
        record.options.duration = 300;
      }
      state.records.push(record); state.activeId = record.id; instanceActiveId = record.id;
      persist(state, record);
      return record.id;
    }
    // Save a completed Campfire set into the same open record. Finishing
    // normally replaces this snapshot. No duplicate session or raw signal.
    function checkpoint(id, result) {
      var state=readStored(), record=byId(state,id);
      if(!record || record.status!=='running' || instanceActiveId!==id ||
         record.owner!==tabId || record.options.mode!=='breathe' || !result ||
         !result.timing?.breath?.sets?.some(function(s){return s.completed;}))return false;
      record.checkpointAt=Date.now();
      record.result={stage:'rest',elapsed:Math.max(0,result.elapsed),timing:clone(result.timing)};
      return persist(state,record);
    }
    function finish(id, result) {
      result = result || {};
      var state = readStored(), record = byId(state, id);
      if (!record) { var missing = new Error('Reset record was not found.'); missing.code = 'NOT_FOUND'; throw missing; }
      if (record.status !== 'running' || instanceActiveId !== id) { var stale = new Error('Reset record is no longer active in this tab.'); stale.code = 'STALE'; throw stale; }
      if (statuses.indexOf(result.status) < 0) { var bad = new Error('Reset status is invalid.'); bad.code = 'STATUS'; throw bad; }
      var elapsed = finite(result.elapsed) ? Math.max(0, result.elapsed) : 0;
      delete record.checkpointAt;
      record.status = result.status; record.finishedAt = Date.now();
      record.result = {stage: text(result.stage, 48), elapsed: elapsed, timing: clone(result.timing || null), reason: text(result.reason, 160)};
      record.owner = record.owner || tabId;
      state.activeId = null; instanceActiveId = null; persist(state, record);
      return clone(record);
    }
    function mark(id, stage, elapsed) {
      var state = readStored(), record = byId(state, id);
      if (!record || record.status !== 'running' || instanceActiveId !== id || record.owner !== tabId) return false;
      record.marks.push({stage: text(stage, 48), elapsed: finite(elapsed) ? Math.max(0, elapsed) : 0, at: Date.now()});
      return persist(state, record);
    }
    function rate(id, values) {
      values = values || {};
      var state = readStored(), record = byId(state, id);
      if (!record || record.status !== 'complete') { var pending = new Error('Only a complete Reset session can be rated.'); pending.code = 'PENDING'; throw pending; }
      if (record.options.mode==='breathe')throw new Error('BreathTracker saves sessions without ratings.');
      if (record.options.mode==='nightfall') {
        if (record.rating || !['less','same','more'].includes(values.calm)) {
          var error = new Error('Choose a single Nightfall reflection.'); error.code = 'RATING'; throw error;
        }
        record.rating = {calm:values.calm, at:Date.now()};
        persist(state, record);
        return clone(record);
      }
      var strength = Number(values.strength), comfort = values.comfort;
      var meditation=record.options.meditation===true;
      var answered=meditation ? ['less','same','more'].includes(values.calm) : typeof values.again === 'boolean';
      if (!Number.isInteger(strength) || strength < 1 || strength > 5 || (comfort !== 'comfortable' && comfort !== 'uncomfortable') || !answered) {
        var invalid = new Error('Please answer all three questions.'); invalid.code = 'RATING'; throw invalid;
      }
      record.rating = {strength: strength, comfort: comfort, at: Date.now()};
      if (meditation) record.rating.calm=values.calm;
      else record.rating.again=values.again;
      persist(state, record);
      return clone(record);
    }
    function history() {
      return readStored().records.map(function(r){
        // A new instance can show the last intact set after process loss.
        // Leave storage and any still-running owner untouched.
        var copy=clone(r);
        if(copy.status==='running' && finite(copy.checkpointAt) && copy.id!==instanceActiveId){
          copy.status='interrupted';copy.finishedAt=copy.checkpointAt;
        }
        return copy;
      }).sort(function (a, b) { return b.startedAt - a.startedAt || a.id.localeCompare(b.id); });
    }
    // Descriptive personal counts only. Avoid pooling different playback conditions.
    function compare(options) {
      const empty=()=>({total:0,calmer:0,comfortable:0});
      const groups={guided:empty(),free:empty()};
      for (const record of readStored().records) {
        const o=record.options, r=record.rating;
        if (!o?.meditation || record.status!=='complete' || !r?.calm ||
            o.duration!==300 || o.kind!==options.kind || o.nightMode!==options.nightMode ||
            o.sound!==options.sound || record.result?.timing?.displayChanges?.length) continue;
        const group=o.guided?groups.guided:groups.free;
        group.total++;
        if (r.calm==='more') group.calmer++;
        if (r.comfort==='comfortable') group.comfortable++;
      }
      return groups;
    }
    function refresh() {
      var state = readStored();
      return {active: instanceActiveId ? clone(byId(state, instanceActiveId)) : null,
        records: state.records.map(clone).sort(function (a, b) { return b.startedAt - a.startedAt || a.id.localeCompare(b.id); }),
        storageAvailable: storageAvailable};
    }
    return {start:start, finish:finish, checkpoint:checkpoint, mark:mark, rate:rate, history:history, refresh:refresh, compare:compare,
      storageAvailable:function () { return storageAvailable; }};
  }
  return function (options) { return createJournal(options); };
}));
