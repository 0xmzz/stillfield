const test = require('node:test');
const assert = require('node:assert/strict');
const {createDetector, open} = require('../public/breath-input.js');

test('speaker fire rejects bass, ticks and isolated transients while keeping the wide mouth signal',async()=>{
  let time=0,channels=[],values=[.00001,.00001,.00001,.00001,.00001];
  const node=i=>({Q:{},frequency:{},connect(){},disconnect(){},getFloatTimeDomainData(a){a.fill(values[i]);}});
  const ctx={state:'running',createMediaStreamSource:()=>node(-1),createBiquadFilter:()=>node(-1),
    createAnalyser(){const a=node(channels.length);channels.push(a);return a;},resume(){},close(){}};
  const h=await open({live:true,headphones:false,mouth:true,direct:true,attackFloor:.00023,
    calibrationMs:100,calibrationMinSamples:4,getUserMedia:async()=>({getTracks:()=>[{readyState:'live',stop(){}}]}),
    AudioContext:class{constructor(){return ctx;}},now:()=>time+=20});
  h.setPlayback(true,true);
  values=[.012,.003,.00001,.015,.006];
  for(let i=0;i<80;i++){
    values[2]=i%13===0?.011:.00001;
    const f=h.frame(time+=16);
    assert(!f.onset&&f.level<f.on&&f.wide);
  }
  values=[.003,.0008,.00034,.001,.004];
  let found=false;
  for(let i=0;i<20;i++){
    const f=h.frame(time+=16);
    if(i>1)assert(Math.abs(f.level-.003)<1e-6&&f.wide);
    found||=f.onset;
  }
  assert(found);
  h.setPlayback(false);values[2]=0;
  assert(h.frame(time+=16).level>.0029);
  h.close();
});

function calibrate(detector, level = .01) {
  for (let t = 0; t <= 700; t += 50) detector.sample(level, t);
}

test('calibrates a quiet room and emits one onset until the level falls', () => {
  const detector = createDetector({calibrationMs:200, calibrationMinSamples:4, attackFloor:.04, attackRatio:2});
  for (let t = 0; t <= 200; t += 50) detector.sample(.01, t);
  assert.equal(detector.status(), 'ready');
  assert.equal(detector.sample(.12, 300), true);
  assert.equal(detector.signal().detected, true);
  assert(detector.signal().strength > 0 && detector.signal().strength <= 1);
  assert.equal(detector.sample(.12, 1000), false);
  assert.equal(detector.sample(.01, 1100), false);
  assert.equal(detector.sample(.12, 1200), true);
});

test('marks a noisy calibration and never mislabels loud room sound', () => {
  const detector = createDetector({calibrationMs:200, calibrationMinSamples:4, noisyRms:.1});
  for (let t = 0; t <= 200; t += 50) detector.sample(.14, t);
  assert.equal(detector.status(), 'noisy');
  assert.equal(detector.sample(.8, 400), false);
});

test('caps the detector to one event per refractory window and ignores bad values', () => {
  const detector = createDetector({calibrationMs:200, calibrationMinSamples:4, refractoryMs:600});
  calibrate(detector, .01);
  assert.equal(detector.sample(NaN, 300), false);
  assert.equal(detector.sample(.9, 400), true);
  assert.equal(detector.sample(.01, 500), false);
  assert.equal(detector.sample(.9, 800), false);
  assert.equal(detector.sample(.01, 900), false);
  assert.equal(detector.sample(.9, 1100), true);
});

test('open returns an explicit unavailable fallback and never requests playback output', async () => {
  const tracks = [{stopped:false, stop(){this.stopped = true;}}];
  const handle = await open({
    getUserMedia: async () => ({getTracks:() => tracks}),
    AudioContext: class {
      constructor(){this.closed=false;}
      createAnalyser(){return {fftSize:1024,smoothingTimeConstant:0, getFloatTimeDomainData(a){a.fill(0);}};}
      createMediaStreamSource(){return {connect(){},disconnect(){}};}
      close(){this.closed=true;return Promise.resolve();}
    },
    calibrationMs:100,
    calibrationMinSamples:2,
  });
  assert.equal(handle.status(), 'ready');
  handle.close();
  assert.equal(tracks[0].stopped, true);
  assert.equal(handle.poll(1000), false);
});

test('denied permission is cleanly represented as unavailable', async () => {
  const handle = await open({getUserMedia: async () => { throw new Error('denied'); }, AudioContext: class {}});
  assert.equal(handle.status(), 'unavailable');
  assert.match(handle.reason, /denied/i);
});

test('aborted permission does not wait for a late browser grant', async () => {
  const controller = new AbortController();
  const tracks = [{stopped:false, stop(){this.stopped = true;}}];
  const promise = open({
    signal: controller.signal,
    getUserMedia: () => new Promise(resolve => setTimeout(() => resolve({getTracks:() => tracks}), 80)),
    AudioContext: class {}
  });
  controller.abort();
  const handle = await promise;
  assert.equal(handle.status(), 'unavailable');
  await new Promise(resolve => setTimeout(resolve, 100));
  assert.equal(tracks[0].stopped, true);
});

test('live calibration keeps a loud first breath from becoming the room floor', () => {
  const detector = createDetector({live:true, calibrationMs:200, calibrationMinSamples:4, attackFloor:.02});
  for (let t = 0; t <= 150; t += 50) detector.sample(.7, t);
  detector.sample(.01, 200);
  assert.equal(detector.status(), 'ready');
  assert(detector.noiseFloor() < .05);
  assert.equal(detector.sample(.12, 300), true);
  assert(detector.signal().strength > .2);
});

test('live noisy calibration can recover after a quiet gap', () => {
  const detector = createDetector({live:true, calibrationMs:200, calibrationMinSamples:4, noisyRms:.1});
  for (let t = 0; t <= 200; t += 50) detector.sample(.2, t);
  assert.equal(detector.status(), 'noisy');
  detector.sample(.01, 250); detector.sample(.01, 300); detector.sample(.01, 350);
  assert.equal(detector.status(), 'ready');
  assert.equal(detector.sample(.12, 450), true);
});

test('live microphone path requests echo cancellation and filters speaker bass', async () => {
  const tracks = [{readyState:'live', stopped:false, listeners:{}, stop(){this.stopped=true;this.readyState='ended';this.listeners.ended?.forEach(fn=>fn());},
    addEventListener(name,fn){(this.listeners[name]??=[]).push(fn);}}];
  const frequencies = [], constraints = [];
  let level = .01, clock = 0;
  const node = () => ({frequency:{value:0}, type:'', fftSize:0, smoothingTimeConstant:0,
    connect(){}, disconnect(){}, getFloatTimeDomainData(a){a.fill(level);}});
  const audio = {state:'running', resume(){this.state='running';}, close(){this.state='closed';return Promise.resolve();},
    createAnalyser:node, createBiquadFilter(){const n=node();frequencies.push(n.frequency);return n;},
    createMediaStreamSource(){return {connect(){},disconnect(){}};}};
  const handle = await open({
    live:true, headphones:false, calibrationMs:100, calibrationMinSamples:2,
    getUserMedia: async opts => {constraints.push(opts);return {getTracks:()=>tracks};},
    AudioContext: class { constructor(){return audio;} },
    now:()=>clock
  });
  assert.deepEqual(constraints[0].audio, {echoCancellation:true,noiseSuppression:false,autoGainControl:false});
  assert(frequencies.some(f => f.value === 650));
  assert.equal(handle.status(), 'ready');
  const floor=handle.noiseFloor();
  level = 0; clock = 1300; handle.frame(1300);
  assert.equal(handle.frame(clock).rustle,0);
  for(clock=1350;clock<92000;clock+=50)assert.equal(handle.frame(clock).status,'ready');
  assert(handle.frame(clock).digitalQuiet);
  assert.equal(handle.noiseFloor(),floor);
  level=.03;assert.equal(handle.frame(++clock).digitalQuiet,false);
  tracks[0].muted=true;assert.equal(handle.status(),'unavailable');
  assert.equal(handle.frame(++clock).reason,'muted');
  tracks[0].muted=false;assert.equal(handle.status(),'ready');
  audio.state='suspended';assert.equal(handle.frame(++clock).reason,'suspended');
  await handle.resume();assert.equal(handle.status(),'ready');
  tracks[0].enabled=false;assert.equal(handle.status(),'unavailable');
  tracks[0].enabled=true;assert.equal(handle.status(),'ready');
  tracks[0].stop();assert.equal(handle.frame(++clock).reason,'ended');
  await handle.resume();assert.equal(handle.status(),'unavailable');
  handle.close(); assert.equal(tracks[0].stopped, true);
});
