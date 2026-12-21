'use strict';
// Replay features through the same mic -> detector -> UI -> journal bridge as
// the APK. No live microphone, Android permission or real-time waits needed.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

function session() {
  let ms=0, callback=null, reading=null, last=null, closed=false;
  const store=new Map(), statuses=[], audio=[];
  const ctx=vm.createContext({
    performance:{now:()=>ms},AbortController,
    setInterval(fn){callback=fn;return 1;},clearInterval(){callback=null;},
    localStorage:{
      get length(){return store.size;},key:i=>Array.from(store.keys())[i],
      setItem:(k,v)=>store.set(k,v),getItem:k=>store.get(k)??null,removeItem:k=>store.delete(k)
    },
    Direct:{heartClock:()=>Math.round(99000+ms),status:(...args)=>statuses.push(args),frame:raw=>{last=JSON.parse(raw);}},
    openStillfieldMic:async()=>({status:()=>reading?.status??'ready',frame:()=>reading,close(){closed=true;}}),
    AudioContext:class {constructor(){this.destination={};}resume(){}close(){}},
    createLiveBreathAudio:()=>({update:({breath})=>audio.push(breath.phase),stop(){}}),
  });
  for (const name of ['reset-journal','breath-rounds','breath-phases','live-breath','live-breath-world','breath-check','breath-check-session']) {
    vm.runInContext(fs.readFileSync(path.join(__dirname,'../public',name+'.js'),'utf8'),ctx);
  }
  for(const name of ['fire','pulse','pace','corrections','reports','engine'])
    vm.runInContext(fs.readFileSync(path.join(__dirname,name+'.js'),'utf8'),ctx);
  function feed(seconds, level=.0004, type='in') {
    reading=level==null ? {status:'unavailable',reason:type} :
      {status:'ready',level,on:.003,off:.0018,low:level*(type==='in'?.12:3),
        high:level*(type==='in'?.7:.09),interference:type==='speech',rustle:type==='speech'?.65:0,digitalQuiet:level===0};
    for(let i=0;i<Math.round(seconds*60);i++){ms+=1000/60;if(callback)callback();}
    return last;
  }
  function pair(){feed(.96,.013);feed(.32);feed(.88,.026,'out');return feed(.34);}
  function hr(bpm,delay=0){ctx.engine.heart(bpm,ctx.Direct.heartClock()-delay);}
  return {ctx,feed,pair,statuses,audio,hr,store,closed:()=>closed,records:()=>ctx.createResetJournal().history()};
}

// Put six band summaries on the replay path used by the headset. The
// synthetic sounds can be labelled backwards to expose circular training.
function tappedSession(tuned=false) {
  const s=session(),open=s.ctx.openStillfieldMic;
  if(tuned){
    // Independent labelled examples for the same two synthetic sound shapes.
    const db=x=>20*Math.log10(x);
    const pair=[[db(.12),db(.7),0,-18,-12,-4,4,12,18],
                [db(3),db(.09),0,18,12,4,-4,-12,-18]];
    const profile=s.ctx.StillfieldCheck.fitMouthPairs([pair,pair,pair,pair]);
    assert(s.ctx.StillfieldCheck.save({direct:true,mouth:true},profile,{accept:true}));
  }
  s.ctx.openStillfieldMic=async(...args)=>{
    const mic=await open(...args),read=mic.frame;
    mic.frame=()=>{
      const f=read();
      return {...f,wide:true,shape:f.low>f.high?[18,12,4,-4,-12,-18]:[-18,-12,-4,4,12,18]};
    };
    return mic;
  };
  s.saved=()=>JSON.parse([...s.store.entries()].find(([k])=>k.startsWith('stillfield-taps-'))?.[1]||'null');
  s.mark=(d,type=d==='in'?'out':'in')=>{
    const first=s.feed(.4,.014,type);
    assert(first.canCorrect);
    assert(s.ctx.engine.correct(d));
    const changed=s.feed(.42,.014,type);
    assert.equal(changed.corrected,d);
    assert.match(changed.top,d==='in'?/^In /:/^Out /);
    assert.equal(first.count,changed.count);
    return s.feed(.4,0);
  };
  return s;
}

test('sound and movement follow changing tempo without a direction, tap or guide',async()=>{
  const {ctx,feed}=tappedSession();
  ctx.Direct.passage=cue=>cue;
  assert(await ctx.engine.start({handsFree:true,guide:false}));
  const first=feed(.8,0);
  assert.deepEqual([first.breathEnergy,first.breathDepth,first.breathRate,first.breathBloom],[0,0,0,0]);
  function repeat(length){
    let b;
    for(let i=0;i<5;i++){
      feed(.2,0);
      b=feed(length,.016,i%2?'out':'in');
      assert.equal(b.breathBloom,0);assert.equal(b.pace,undefined);
      assert.equal(b.worldFlow,0);assert(b.liveTone&&b.breathEnergy>.8);
      assert.equal(b.cue,0);
    }
    return b;
  }
  const quick=repeat(.46),slow=repeat(2.4),again=repeat(.54);
  assert(quick.breathRate>.8&&slow.breathRate<.2&&again.breathRate>.8);
  assert(quick.breathDepth<.4&&slow.breathDepth>.85);
  ctx.engine.stop();
});

test('relative strength changes at the same duration, independently of audio settings',async()=>{
  async function replay(level,sound){
    const {ctx,feed}=tappedSession();
    assert(await ctx.engine.start({handsFree:true,sound}));
    feed(1.3,.028);feed(.43,0);
    const b=feed(.86,level,'out');
    assert.equal(b.liveTone,sound);
    ctx.engine.stop();return b;
  }
  const faint=await replay(.006,true),strong=await replay(.027,true),muted=await replay(.027,false);
  assert(strong.breathDepth>faint.breathDepth*1.6&&strong.breathEnergy>faint.breathEnergy);
  assert.equal(muted.breathDepth,strong.breathDepth);
  assert.equal(muted.breathEnergy,strong.breathEnergy);
});

test('a clean pause arms just one restart swell without advancing the film',async()=>{
  for(const gap of [2.4,8.5]){
    const {ctx,feed,pair}=session();
    ctx.Direct.passage=cue=>cue;
    await ctx.engine.start({handsFree:true});
    pair();
    const quiet=feed(gap,0),serial=gap>5?1:0;
    assert(quiet.breathEnergy<.005&&quiet.breathDepth<.005);
    assert.equal(quiet.breathBloom,0);assert.equal(quiet.filmSerial,serial);
    const resume=feed(.55,.017);
    assert(resume.breathEnergy>.6&&resume.breathBloom>.75);
    assert.equal(resume.filmSerial,serial);
    const continuous=feed(1.65,.017);
    assert.equal(continuous.breathBloom,0);assert.equal(continuous.filmSerial,serial);
    feed(.18,0);assert.equal(feed(.63,.021,'out').breathBloom,0);
    ctx.engine.stop();
  }
});

test('speech and missing audio disarm a pending swell, and a click cannot start one',async()=>{
  for(const [level,type] of [[.021,'speech'],[null,'muted']]){
    const {ctx,feed,pair}=session();
    await ctx.engine.start({handsFree:true});pair();
    feed(2.6,0);
    const rejected=feed(.6,level,type);
    assert.equal(rejected.liveTone,false);
    assert.deepEqual([rejected.breathEnergy,rejected.breathRate,rejected.breathDepth,rejected.breathBloom],[0,0,0,0]);
    feed(.38,0);
    const click=feed(.035,.06);
    assert.equal(click.breathEnergy,0);assert.equal(click.breathBloom,0);
    feed(.38,0);
    const next=feed(.65,.022);
    assert.equal(next.breathBloom,0);
    ctx.engine.stop();
  }
});

test('live world signals are slow, directional only when known, and neutral after silence',async()=>{
  const {ctx,feed}=tappedSession(true),api=ctx.engine;
  ctx.Direct.passage=cue=>cue;
  assert(await api.start({handsFree:true}));
  const idle=feed(.35,0);
  assert.equal(idle.worldOpen,.38);
  assert.equal(idle.worldFlow,0);
  assert.equal(idle.worldPulse,0);

  // The replay produces an accepted inhale followed by an exhale. Direction
  // is intentionally inferred by the same live detector as the headset.
  feed(.96,.013,'in');
  const inhale=feed(.24,.013,'in');
  assert(inhale.worldOpen>.38);
  assert(inhale.worldFlow>0);
  assert(inhale.worldPulse>0);

  const quiet=feed(.28,0);
  assert(quiet.worldPulse<inhale.worldPulse);
  feed(.88,.026,'out');
  const exhale=feed(.30,.026,'out');
  assert(exhale.worldFlow<0);
  assert(exhale.worldOpen<inhale.worldOpen);

  const still=feed(4,0);
  assert(Math.abs(still.worldOpen-.38)<.08);
  assert(Math.abs(still.worldFlow)<.12);
  assert(still.worldPulse<.06);
  api.stop();
});

test('world signals stay neutral for speech, unavailable input, calibration and preview',async()=>{
  const {ctx,feed}=session(),api=ctx.engine;
  assert(await api.start({handsFree:true}));
  feed(.8,.02,'in');
  const speech=feed(.6,.02,'speech');
  assert(Math.abs(speech.worldFlow)<.2);
  assert(speech.worldPulse<.08);
  const unavailable=feed(.5,null,'muted');
  assert(Math.abs(unavailable.worldOpen-.38)<.08);
  assert(Math.abs(unavailable.worldFlow)<.12);
  api.stop();

  const checkSession=session(),checkApi=checkSession.ctx.engine;
  assert(await checkApi.start({calibrating:true}));
  const check=checkSession.feed(.8,.02,'in');
  assert.deepEqual([check.worldOpen,check.worldFlow,check.worldPulse],[.38,0,0]);
  checkApi.stop();
  const previewSession=session(),previewApi=previewSession.ctx.engine;
  assert(await previewApi.preview({}));
  const preview=previewSession.feed(.8,0);
  assert.deepEqual([preview.worldOpen,preview.worldFlow,preview.worldPulse],[.38,0,0]);
  previewApi.stop();
});

test('a late correction changes the live direction and bar without extra counts, cues or clock drift',async()=>{
  const corrected=tappedSession(true),reference=tappedSession(true);
  for(const s of [corrected,reference]){
    s.ctx.Direct.passage=cue=>cue;
    await s.ctx.engine.start({handsFree:true,guide:true});
    assert.match(s.feed(.44,.015,'out').top,/^Out /);
  }
  const api=corrected.ctx.engine;
  assert(api.correct('in'));assert(!api.correct('out'));
  const now=corrected.feed(.48,.015,'out'),baseline=reference.feed(.48,.015,'out');
  assert.equal(now.corrected,'in');assert.equal(now.pace.direction,'in');
  assert.match(now.top,/^In /);assert(now.fill>baseline.fill);
  assert(now.worldFlow>0);assert(baseline.worldFlow<0);
  assert.equal(now.count,baseline.count);
  assert.equal(corrected.saved(),null);
  for(const wait of [.42,1.1,3.2,1.4,4]){
    const a=corrected.feed(wait,0),b=reference.feed(wait,0);
    assert.equal(a.cue,b.cue);assert.equal(a.count,b.count);assert.equal(a.top,b.top);
    if(wait===.42)assert.equal(a.tapNote,'Example saved');
    else if(a.cue){assert.equal(a.canCorrect,false);assert.equal(api.correct('in'),false);}
    else assert.equal(a.canCorrect,true);
  }
  assert.equal(corrected.saved().rows.length,1);
  assert.equal(corrected.feed(1,.02).canCorrect,false);
  reference.feed(1,.02);
  assert.equal(api.correct('out'),false);
  assert.equal(corrected.feed(3,0).cue,2);assert.equal(api.correct('in'),false);
  reference.feed(3,0);
  api.stop();reference.ctx.engine.stop();
  assert.equal(api.correct('out'),false);
  assert.equal(corrected.records()[0].result.timing.breath.sets[0].quiet,
               reference.records()[0].result.timing.breath.sets[0].quiet);
});

test('tap before a sound expires without fabricating a breath, or attaches to just the next onset',async()=>{
  const {ctx,feed,saved,records}=tappedSession(true),api=ctx.engine;
  assert(await api.start({handsFree:true,guide:true}));
  assert(feed(.2,0).canCorrect);
  assert(api.correct('out'));const early=feed(.12,0);
  assert.equal(early.pace,null);assert.equal(early.corrected,'out');
  assert.equal(feed(2,0).heard,false);
  assert.equal(saved(),null);assert.equal(records().length,0);
  assert.match(feed(.8,.014,'in').top,/^In /);feed(.4,0);assert.equal(saved(),null);
  assert(api.correct('in'));
  const marked=feed(.73,.014,'out');
  assert.match(marked.top,/^In /);assert.equal(marked.pace.direction,'in');
  feed(1.15,0);assert.equal(saved().rows[0].d,'in');
  assert.match(feed(.74,.014,'out').top,/^Out /);
  feed(.4,0);assert.equal(saved().rows.length,1);
  api.stop();
});

test('speech, mute, a disputed segment, preview, calibration and one-sound mode never train tap learning',async()=>{
  const {ctx,feed,saved}=tappedSession(),api=ctx.engine;
  assert(await api.start({handsFree:true}));
  feed(.4,.02);assert(api.correct('out'));feed(.42,.02);assert(api.correct('in'));
  feed(.38,.02);feed(.4,0);assert.equal(saved(),null);
  feed(.4,.02);assert(api.correct('in'));
  assert(!feed(.72,.02,'speech').canCorrect);assert(!api.correct('out'));feed(3,0);
  assert.equal(saved(),null);
  feed(.43,.02);assert(api.correct('out'));
  assert(!feed(.2,null,'muted').canCorrect);assert(!api.correct('in'));feed(.5,0);
  assert.equal(saved(),null);api.stop();
  for(const options of [{calibrating:true},{hear:'single',handsFree:true}]){
    await api.start(options);assert(!feed(1,.01).canCorrect);assert(!api.correct('in'));api.stop();
  }
  await api.preview({});assert(!feed(1,0).canCorrect);assert(!api.correct('in'));api.stop();
  assert.equal(saved(),null);
});

test('live pairs are temporary, only validated learning persists and it can be forgotten',async()=>{
  const {ctx,feed,mark,store,saved,records}=tappedSession(),api=ctx.engine;
  const start=opts=>api.start({handsFree:true,...opts});
  await start();
  for(let i=0;i<4;i++){mark('in');mark('out');}
  assert.equal(saved().approved,null);
  api.stop();await start();
  mark('in');mark('out');mark('in');
  assert.equal(saved().approved,null);
  assert.equal(mark('out').tapNote,'Next session');
  assert(saved().approved);assert.equal(saved().rows.length,12);
  assert(!/level|audio|pcm|heart|pulse|frames|samples/.test(JSON.stringify(saved())));
  assert.equal(api.resetCorrections(),false);
  const live=feed(.72,.014,'out');
  assert.match(live.top,/^In /);assert.match(live.sub,/Matched your sound/);api.stop();
  await start({headphones:true});assert.match(feed(.72,.014,'out').top,/^Breath /);api.stop();
  await start();assert.match(feed(.72,.014,'out').top,/^In /);feed(.42,0);
  assert.match(feed(.72,.014,'in').top,/^Out /);api.stop();
  const count=records().length;
  store.set('stillfield-mic-fit-v5-mouth-headphones','formal');
  assert(api.resetCorrections());assert.equal(saved(),null);
  assert.equal(store.get('stillfield-mic-fit-v5-mouth-headphones'),'formal');
  assert.equal(records().length,count);
  await start();assert.match(feed(.72,.014,'out').top,/^Breath /);api.stop();
});

test('one-sided or contradictory held-out taps cannot approve a profile and storage stays bounded',async()=>{
  const {ctx,mark,saved,store}=tappedSession(),api=ctx.engine;
  await api.start({handsFree:true});
  for(let i=0;i<19;i++)mark('out');
  assert.equal(saved().rows.length,14);assert.equal(saved().approved,null);
  for(let i=0;i<4;i++){mark('in');mark('out');}
  mark('in');mark('out');mark('in','in');mark('out');
  assert.equal(saved().approved,null);
  assert(saved().rows.length<=28);
  api.stop();
  const key=[...store.keys()].find(k=>k.startsWith('stillfield-taps-'));
  store.set(key,'{broken');
  assert(await api.start({handsFree:true}));
  mark('out');assert.equal(saved().rows.length,1);api.stop();
});

test('a later failed challenge keeps the approved model, and old examples age out',async()=>{
  const {ctx,mark,store,saved,feed}=tappedSession(),api=ctx.engine;
  await api.start({handsFree:true});
  for(let i=0;i<6;i++){mark('in');mark('out');}
  const accepted=saved().approved;
  assert(accepted);
  mark('in','in');mark('out','out');
  assert.deepEqual(saved().approved,accepted);api.stop();
  const key=[...store.keys()].find(k=>k.startsWith('stillfield-taps-'));
  const data=saved();
  const old=Date.now()-31*86400000;
  data.approved.oldest=old;data.rows.forEach(r=>r.t=old);store.set(key,JSON.stringify(data));
  await api.start({handsFree:true});assert.match(feed(.8,.014,'out').top,/^Breath /);
  feed(.4,0);mark('in');assert.equal(saved().rows.length,1);assert.equal(saved().approved,null);
  api.stop();
});

test('storage failure keeps the correction transient and microphone tracking alive',async()=>{
  const {ctx,feed,mark,saved}=tappedSession(),api=ctx.engine,write=ctx.localStorage.setItem;
  ctx.localStorage.setItem=(k,v)=>{if(k.startsWith('stillfield-taps-'))throw Error('quota');write(k,v);};
  await api.start({handsFree:true});
  assert.equal(mark('in').tapNote,'Tempo only');
  assert.equal(saved(),null);
  assert.equal(feed(5.5,0).cue,1);api.stop();
});

test('a successful formal mouth check supersedes tap learning on that route',async()=>{
  const {ctx,mark,feed,saved,store}=tappedSession(),api=ctx.engine;
  await api.start({handsFree:true});
  for(let i=0;i<6;i++){mark('in');mark('out');}
  assert(saved().approved);api.stop();
  await api.start({calibrating:true});feed(3,0);
  for(let cycle=0;cycle<12;cycle++){
    feed(1.95,.013,'in');feed(.36,0);feed(2.35,.026,'out');feed(.34,0);
  }
  feed(.25,0);
  assert.equal(saved(),null);assert(store.has('stillfield-mic-fit-v5-mouth-speakers'));
  await api.start({handsFree:true});assert.match(feed(.7,.011,'in').top,/^In /);api.stop();
});

test('only a requested PC check sends bounded live data, and no mic check creates a journal entry',async()=>{
  const {ctx,feed,records,closed}=session(),samples=[],reports=[];
  ctx.Direct.checkSample=raw=>samples.push(JSON.parse(raw));
  ctx.Direct.checkReport=raw=>reports.push(JSON.parse(raw));
  assert(await ctx.engine.start({handsFree:true,usbCheck:true}));
  feed(1,0);ctx.engine.stop();
  assert(await ctx.engine.start({calibrating:true}));
  feed(4,.011);ctx.engine.pause();
  assert.equal(samples.length+reports.length,0);
  assert(await ctx.engine.start({calibrating:true,usbCheck:true,reverseDirections:true,mouth:false}));
  feed(3,0);
  for(let n=0;n<12;n++){
    feed(1.95,.013,'in');feed(.36,0);feed(2.35,.026,'out');feed(.34,0);
  }
  feed(.2,0);
  assert(closed());assert.equal(records().length,0);
  assert(samples.length>420&&samples.length<=505);
  for(const sample of samples){
    assert.deepEqual(Object.keys(sample).sort(),['baseline','detected','elapsed','expected','route','stage','strength']);
    assert(Math.abs(sample.strength)<=60);
  }
  const s=samples.find(b=>b.elapsed>49&&b.elapsed<49.5);
  assert.equal(s.route,'mouth');assert.equal(s.expected,'in');
  assert.equal(s.detected,'in');assert.equal(s.baseline,'out');
  assert.equal(reports.length,1);assert.equal(reports[0].saved,true);
  assert.deepEqual(reports[0].detail.hits,[3,3,3,3]);
  assert.deepEqual(reports[0].detail.prior,[0,0,0,0]);
  assert(!/level|blocks|shape|templates|profile|pulse/.test(JSON.stringify(reports[0])));
});

test('muting the mic cancels a PC check and discards the live sample stream',async()=>{
  const {ctx,feed,statuses,records,closed}=session(),events=[];
  ctx.Direct.checkSample=()=>events.push('sample');
  ctx.Direct.checkReport=()=>events.push('report');
  assert(await ctx.engine.start({calibrating:true,usbCheck:true}));
  feed(10,.02);feed(.5,null,'muted');
  const count=events.length;feed(60,.02);
  assert.equal(events.length,count);assert(count>0);assert(!events.includes('report'));
  assert.equal(statuses.at(-1)[0],'error');assert(closed());assert.equal(records().length,0);
});

test('one distinct pair matches a reversed wearer right away but never trains a stored profile by itself',async()=>{
  const {ctx,feed,mark,saved}=tappedSession(),api=ctx.engine;
  await api.start({handsFree:true,guide:true,sound:false});
  const untrained=feed(.8,.014,'in');
  assert.match(untrained.top,/^Breath /);assert.equal(untrained.pace.direction,'unknown');
  assert.equal(untrained.worldFlow,0);assert(untrained.worldPulse>0);
  feed(.4,0);
  mark('in','out');mark('out','in');
  assert.equal(saved().approved,null);
  const matched=feed(1,.018,'in');
  assert.equal(matched.pace.direction,'out');assert.match(matched.top,/^Out /);
  assert.match(matched.sub,/Matched your sound/);assert(matched.worldFlow<0);
  api.guide(false);
  const unchanged=feed(4,.011,'in');
  assert.equal(unchanged.pace,undefined);assert.match(unchanged.top,/^Out /);
  assert(unchanged.worldFlow<0);
  api.guide(true);
  assert.equal(feed(2,.018,'in').pace.direction,'out');
  feed(.4,0);
  const opposite=feed(.65,.012,'out');
  assert.match(opposite.top,/^In /);assert.equal(opposite.pace.direction,'in');
  api.stop();await api.start({handsFree:true,guide:true});
  assert.match(feed(.9,.012,'in').top,/^Breath /);api.stop();
});

test('similar mouth sounds and rapid bursts stay neutral even with two different tap labels',async()=>{
  const {ctx,feed,mark}=tappedSession(),api=ctx.engine;
  await api.start({handsFree:true,guide:true});
  mark('out','in');mark('in','in');
  for(let i=0;i<6;i++){
    const b=feed(.48,.014,'in');
    assert.match(b.top,/^Breath /);assert.equal(b.pace.direction,'unknown');
    assert.equal(b.warm,0);assert.equal(b.lift,0);assert.equal(b.drop,0);
    feed(.33,0);
  }
  api.stop();
});

test('neither a visible nor a hidden bar edits counts, gap seconds or film transitions',async()=>{
  const a=tappedSession(true),b=tappedSession(true);
  for(const s of [a,b])await s.ctx.engine.start({handsFree:true,guide:s===a});
  for(const [duration,level,d] of [[.42,.012,'in'],[.46,.019,'out'],[.23,0],
      [2.4,.015,'in'],[.7,0],[4.3,.018,'out'],[4.8,0],[.5,0],[4,0],[1,.015,'in'],[3,0]]){
    const x=a.feed(duration,level,d),y=b.feed(duration,level,d);
    assert.deepEqual([x.count,x.cue,x.filmSerial,x.top,x.worldFlow,x.fill],
                     [y.count,y.cue,y.filmSerial,y.top,y.worldFlow,y.fill]);
    assert.equal(y.pace,undefined);
  }
  for(const s of [a,b])s.ctx.engine.stop();
  assert.equal(a.records()[0].result.timing.breath.sets[0].quiet,b.records()[0].result.timing.breath.sets[0].quiet);
});

test('the bar follows live input without counting prompts or persisting through Serene',async()=>{
  const {ctx,feed,pair,records}=session(),open=ctx.openStillfieldMic;
  let guarded=null;
  ctx.openStillfieldMic=async(...args)=>({...await open(...args),setPlayback:v=>{guarded=v;}});
  ctx.Direct.passage=cue=>cue;
  assert(await ctx.engine.start({handsFree:true,guide:true,sound:true}));
  assert.equal(feed(.1,0).pace,null);
  const next=feed(2.4,0);
  assert.equal(next.pace,null);assert.equal(next.count,0);
  assert.equal(feed(8,0).pace,null);
  assert.equal(records().length,0);assert.equal(guarded,false);
  ctx.engine.guide(false);assert.equal(Object.hasOwn(feed(.2,0),"pace"),false);
  ctx.engine.guide(true);assert.equal(feed(.15,0).pace,null);
  pair();
  const rest=feed(5.5,0);
  assert.equal(rest.count,1);assert.equal(rest.cue,1);assert.equal(rest.pace,null);
  assert.equal(guarded,true);
  feed(3,0);
  assert.equal(feed(1,.018).pace,null);
  assert.equal(feed(2,0).cue,2);assert.equal(guarded,true);
  feed(16,0);assert.equal(guarded,false);
  ctx.engine.stop();
});

test('hands-free startup stays idle through quiet or speech and makes no empty setup record',async()=>{
  const {ctx,feed,records,closed}=session(),commands=[];
  ctx.Direct.passage=cue=>{commands.push(cue);return cue;};
  assert(await ctx.engine.start({handsFree:true}));
  const b=feed(52,0);assert.equal(b.heard,false);assert.equal(b.top,'Breathe naturally');
  feed(1.6,.03,'speech');assert.equal(feed(11,0).heard,false);
  assert.deepEqual(commands,[]);assert(!closed());ctx.engine.stop();
  assert.equal(records().length,0);
});

test('hands-free Deep Waves lasts through a long pause after just one breath and captures Return',async()=>{
  const {ctx,pair,feed,records,closed}=session(),cues=[];
  ctx.Direct.passage=cue=>{if(cues.at(-1)!==cue)cues.push(cue);return cue;};
  assert(await ctx.engine.start({handsFree:true}));
  feed(.25,0);assert(pair().heard);const gap=feed(10.3,0);
  assert.match(gap.top,/Serene\s+0:10$/);assert.match(gap.output,/Deep Waves/);
  assert.equal(gap.count,1);assert.equal(feed(50,0).cue,1);assert(!closed());
  assert.equal(feed(.95,.013).cue,1);assert.equal(feed(7,0).cue,2);assert.equal(feed(8.1,0).cue,0);
  ctx.engine.stop();assert.deepEqual(cues,[1,2,0]);
  const rec=records()[0];assert.equal(rec.status,'complete');
  const set=rec.result.timing.breath.sets[0];assert.equal(set.quietBasis,'exhale');
  assert(set.quiet>60 && set.returnQuiet>=15);
});

test('Three skies can begin only after capture closes and a completed run is saved',async()=>{
  const {ctx,pair,feed,records,closed,statuses,hr}=session();
  const events=[];
  ctx.Direct.sessionSaved=()=>events.push([closed(),records()[0]?.status,statuses.at(-1)?.[0]]);
  await ctx.engine.start({handsFree:true,heart:true});
  feed(.25,0);pair();hr(72);feed(60,0);
  assert.deepEqual(events,[]);
  ctx.engine.stop();ctx.engine.stop();
  assert.equal(events.length,1);
  assert.deepEqual(events[0].slice(0,2),[true,'complete']);
  assert.notEqual(events[0][2],'ended');
  assert.equal(statuses.at(-1)[0],'ended');
  assert.equal(records().length,1);
});

test('no Three skies handoff from preview, empty capture, interruption, or a storage error',async()=>{
  for (const kind of ['preview','empty','interrupted','storage']) {
    const {ctx,pair,feed}=session();
    let saved=0;
    ctx.Direct.sessionSaved=()=>saved++;
    if(kind==='preview')ctx.engine.preview({});
    else await ctx.engine.start({handsFree:true});
    feed(.25,0);
    if(kind==='interrupted'||kind==='storage')pair();
    if(kind==='storage')ctx.localStorage.setItem=()=>{throw Error('storage full');};
    if(kind==='interrupted')ctx.engine.pause();
    else ctx.engine.stop();
    assert.equal(saved,0,kind);
  }
});

test('hands-free estimate ignores a short unconfirmed knock inside the quiet interval',async()=>{
  const {ctx,feed}=session();await ctx.engine.start({handsFree:true});
  feed(.88,.013);feed(4,0);feed(.08,.02);const gap=feed(6.2,0);
  assert.match(gap.top,/Serene\s+0:10.*Estimated/);
  ctx.engine.stop();assert.match(ctx.engine.history()[0],/~10\.\ds/);
});

test('a long mute is missing input, never a hold, disconnection or re-open request',async()=>{
  const {ctx,feed,pair,closed}=session();const open=ctx.openStillfieldMic;
  let calls=0;ctx.openStillfieldMic=(...args)=>{calls++;return open(...args);};
  await ctx.engine.start({handsFree:true});pair();feed(2,0);
  const mute=feed(14,null,'muted');
  assert.equal(mute.cue,0);assert.equal(mute.phase,'unavailable');assert(!closed());
  assert.equal(feed(3,0).cue,0);assert.equal(calls,1);
  pair();assert.equal(feed(5.4,0).cue,1);ctx.engine.stop();
});

test('hands-free input can reopen in place, and ignores a late replacement after focus loss',async()=>{
  const {ctx,feed,pair,records}=session();const open=ctx.openStillfieldMic;
  let calls=0,resolve,lateClosed=false;
  ctx.openStillfieldMic=(...args)=>++calls===1?open(...args):new Promise(r=>resolve=r);
  await ctx.engine.start({handsFree:true});pair();
  assert.equal(feed(.2,null,'ended').cue,0);assert.equal(calls,2);
  feed(.5,0);resolve(await open());await new Promise(setImmediate);
  assert.equal(feed(3,0).cue,0);pair();assert.equal(feed(5.4,0).cue,1);
  feed(.1,null,'ended');assert.equal(calls,3);
  ctx.engine.pause();resolve({status:()=>'ready',close:()=>{lateClosed=true;}});
  await new Promise(setImmediate);assert(lateClosed);
  assert.equal(records().length,1);assert.equal(records()[0].status,'interrupted');
});

test('the hands-free retry budget is bounded when a lost microphone cannot return',async()=>{
  const {ctx,feed,pair,statuses}=session();const open=ctx.openStillfieldMic;
  let calls=0;ctx.openStillfieldMic=async()=>{if(++calls>1)throw Error('offline');return open();};
  await ctx.engine.start({handsFree:true});pair();
  for(let i=0;i<6;i++){feed(2,null,'ended');await new Promise(setImmediate);}
  assert.equal(calls,4);assert.equal(statuses.filter(([kind])=>kind==='error').length,1);
  assert.match(statuses.at(-1)[1],/retry/);
});

test('WHOOP timestamps follow actual cues with sound off, and only aggregates reach set history',async()=>{
  const {ctx,feed,hr,records}=session();
  await ctx.engine.start({sound:false,heart:true});
  feed(.6,0);hr(155);assert.equal(feed(.3,0).pulse,null);
  for(const bpm of [71,73,72,70,74,72]){
    feed(.86,.013);hr(bpm);feed(.24);
    feed(.92,.026,'out');feed(.32);
  }
  const early=feed(1.7,0);assert.equal(early.cue,0);assert.equal(early.pulse.delta,0);
  const a=feed(3.6,0);assert.equal(a.cue,1);assert.equal(a.pulse,null);
  for(const bpm of [65,66,67,70,69,67,64]){hr(bpm);feed(.99,0);}
  const r=feed(.88,.017);assert.equal(r.cue,1);
  hr(63,1200);  // Arrived in Return but measured in Serene
  for(const bpm of [74,75,79]){hr(bpm);feed(1,0);}
  const last=feed(.2,0);
  assert.equal(last.pulse.bpm,79);assert.equal(last.pulse.phase,'return');
  assert.equal(last.pulse.delta,7);
  assert.equal(feed(5.1,0).pulse,null);
  ctx.engine.stop();
  const h=records()[0].result.timing.heart;
  assert.equal(h.baseline,72);assert.equal(h.sets.length,1);
  const s=h.sets[0];assert.equal(s.breathing.count,6);assert.equal(s.breathing.median,72);
  assert.equal(s.serene.min,63);assert.equal(s.serene.count,8);
  assert.equal(s.return.median,75);assert.equal(s.return.delta,3);
  assert.deepEqual(Object.keys(s.return).sort(),['count','delta','max','median','min','seconds']);
  let rows;ctx.Direct.heartRows=raw=>{rows=JSON.parse(raw);};
  ctx.engine.heartHistory();assert.equal(rows.length,1);
  assert.equal(rows[0].serene.count,8);assert.equal(rows[0].baseline,72);assert(!rows[0].paused);
});

test('the headset report spans two sets and distinguishes the return inhale from the final pause',async()=>{
  const {ctx,feed,hr,records}=session(),api=ctx.engine;
  let review;ctx.Direct.chart=raw=>{review=JSON.parse(raw);};
  await api.start({handsFree:true,heart:true,sound:false});
  for(let i=0;i<2;i++){
    feed(.85,.013);hr(82-i);feed(.31);feed(.86,.026,'out');hr(78-i);
    const gap=feed(2.2,0);
    assert(gap.targets&&gap.canCorrect);
    assert.equal(gap.filmSerial,i);
    const quiet=feed(4,0);assert(quiet.targets&&!quiet.canCorrect);assert(!api.correct('in'));
    assert.equal(quiet.filmSerial,i+1);
    hr(66-i);feed(1,0);hr(62-i);feed(.6,0);
    feed(.65,.014);hr(83-i);feed(.36,.014);
    const final=feed(1.7,0);assert(final.targets&&!final.canCorrect);
    assert.equal(final.filmSerial,i+1);
    hr(100-i);feed(1,0);hr(94-i);feed(4,0);
    if(!i){feed(.8,.026,'out');feed(.4,0);}
  }
  api.stop();api.report();
  assert.equal(review.total,1);assert.equal(review.sets.length,2);
  assert.equal(review.trends[0].hold,100);assert.equal(review.sets[0].finalHold.max,100);
  assert.equal(review.sets[0].returnInhale.max,83);
  assert.equal(review.sets[1].breath.breaths,1);
  assert(review.sets[0].breath.returnQuiet>5);
  assert.deepEqual([...new Set(review.points.map(p=>p[3]))],[0,1,2,3]);
  assert.deepEqual([...new Set(review.points.map(p=>p[2]))],[1,2]);
  assert.equal(records()[0].result.timing.heart.points,undefined);
  assert(!JSON.stringify(review).includes('shape'));
});

test('WHOOP ignores stale BLE, loss of contact, suspended mic and late callbacks after interruption',async()=>{
  const {ctx,feed,pair,hr,records}=session();
  await ctx.engine.start({heart:true});pair();
  hr(70,2300);assert.equal(feed(.1).pulse,null);
  hr(70);assert.equal(feed(.1).pulse.bpm,70);
  hr(0);assert.equal(feed(.1).pulse,null);
  feed(.5,null,'muted');hr(130);assert.equal(feed(.4,null,'muted').pulse,null);
  ctx.engine.pause();hr(130);
  const summary=records()[0].result.timing.heart;
  assert.equal(summary.sets[0].breathing.count,1);
  assert.equal(summary.sets[0].breathing.delta,null);
  assert.equal(ctx.engine.heartHistory()[0].paused,true);
});

test('heart rate is optional and cannot enter history via preview or calibration',async()=>{
  const {ctx,feed,pair,hr,records}=session();
  ctx.engine.preview({heart:true});hr(72);feed(1.2);ctx.engine.stop();
  await ctx.engine.start({calibrating:true,heart:true});hr(72);feed(.7);ctx.engine.stop();
  assert.equal(records().length,0);
  await ctx.engine.start({});pair();hr(73);assert.equal(feed(.2).pulse,undefined);
  ctx.engine.stop();assert.equal(records()[0].result.timing.heart,undefined);
  assert.equal(ctx.engine.heartHistory().length,0);
});

test('direct engine keeps both musical gaps, counts a fresh set, and lists the earlier set', async()=>{
  const {ctx,feed,pair,records,closed,audio}=session();
  assert(await ctx.engine.start({sound:true}));feed(.4);
  pair();pair();pair();assert.equal(pair().count,4);
  const a=feed(8.4,0);assert.match(a.top,/Serene\s+0:08/);assert.equal(audio.at(-1),'quiet');
  const r=feed(.94,.013);assert(r.returning>0&&r.returning<.5);
  const b=feed(15.15,0);assert.match(b.top,/Final hold/);assert.equal(audio.at(-1),'return');
  assert.equal(closed(),false);
  feed(.88,.026,'out');feed(.44);feed(.73,.013);
  ctx.engine.stop();assert(closed());
  const rec=records()[0];assert.equal(rec.status,'complete');
  const d=rec.result.timing.breath;assert.equal(d.breaths,5);assert.equal(d.rounds,2);
  assert(d.sets[0].quiet>8&&d.sets[0].returnQuiet>14.8);
  const rows=ctx.engine.history();assert.equal(rows.length,2);
  assert.match(rows[1],/Set 1.*~4.*8\.\ds.*15\.\ds/);
});
test('speech alone never starts a set or either quiet timer',async()=>{
  const {ctx,feed,records}=session();await ctx.engine.start({});
  const b=feed(3,.03,'speech');assert.match(b.top,/Filtering speech/);
  assert.equal(b.count,0);assert.equal(feed(8,0).phase,'listening');
  ctx.engine.stop();assert.equal(records()[0].status,'stopped');
});
test('a muted track interrupts timing, recovers on live input, and is closed on loss of focus',async()=>{
  const {ctx,feed,pair,records,closed,audio}=session();await ctx.engine.start({});
  pair();pair();pair();feed(1.7,0);const b=feed(2,null,'muted');
  assert.equal(audio.at(-1),'unavailable');assert.equal(b.top,'Microphone paused');
  assert(!closed());assert.equal(feed(3,0).phase,'listening');
  ctx.engine.pause();assert(closed());assert.equal(records()[0].status,'interrupted');
});
test('an ended track closes once and does not turn a disconnect into a gap',async()=>{
  const {ctx,feed,pair,records,closed,statuses}=session();await ctx.engine.start({});pair();
  feed(.1,null,'ended');ctx.engine.stop();assert(closed());
  assert.equal(statuses.filter(([kind])=>kind==='error').length,1);
  assert.equal(records()[0].status,'interrupted');
});
test('calibration shows its own cues before the first sound, music is gated and no session is logged',async()=>{
  const {ctx,feed,audio,records,closed}=session();await ctx.engine.start({calibrating:true});
  assert.match(feed(.5).top,/mouth/i);assert.equal(audio.length,0);
  assert.match(feed(18.9).top,/mouth/i);ctx.engine.stop();assert(closed());assert.equal(records().length,0);
});

test('one detected breath is enough for the native waves, with or without a detected exhale',async()=>{
  for(const complete of [true,false]){
    const {ctx,feed,pair,records}=session(),commands=[];
    ctx.Direct.passage=cue=>{if(commands.at(-1)!==cue)commands.push(cue);return cue;};
    await ctx.engine.start({sound:true});
    feed(2,0);assert.deepEqual(commands,[]);
    if(complete)pair();else feed(.92,.013);
    feed(.58,0);assert.deepEqual(commands,[]);
    const gap=feed(8,0);assert.equal(gap.cue,1);assert.match(gap.output,/Deep Waves/);
    assert.deepEqual(commands,[1]);
    feed(.97,.016);feed(3,0);
    assert.deepEqual(commands,[1,2]);
    ctx.engine.stop();assert.deepEqual(commands,[1,2,0]);
    const music=records()[0].result.timing.music;
    assert(music.serenePlayed&&music.returnPlayed);assert.equal(music.serene,1);
  }
});

test('Deep Waves preview demonstrates both phases, changes cue without a cut, and never opens capture or history',()=>{
  const {ctx,feed,records,statuses}=session(),commands=[];
  let opened=false;
  ctx.openStillfieldMic=()=>{opened=true;throw Error('preview opened capture');};
  ctx.Direct.passage=cue=>{if(commands.at(-1)!==cue)commands.push(cue);return cue;};
  assert(ctx.engine.preview({sound:false}));
  const start=feed(1);assert.match(start.top,/Deep Waves/);assert.match(start.sub,/Deep Waves/);
  assert.equal(feed(13.8).cue,1);assert.equal(feed(.4).cue,2);
  assert.equal(feed(12.5).cue,2);feed(2.5);
  assert.deepEqual(commands,[1,2,0]);assert.equal(statuses.at(-1)[0],'ended');
  assert.equal(opened,false);assert.equal(records().length,0);
});

test('live Deep Waves acknowledges the actual output and records the choice after a quiet gap',async()=>{
  const {ctx,pair,feed,records}=session(),commands=[];
  ctx.Direct.passage=cue=>{if(commands.at(-1)!==cue)commands.push(cue);return cue;};
  await ctx.engine.start({sound:true});
  pair();const gap=feed(8.4,0);assert.match(gap.output,/Deep Waves/);
  feed(.93,.018);feed(2.2,0);ctx.engine.stop();
  assert.deepEqual(commands,[1,2,0]);
  const music=records()[0].result.timing.music;
  assert(music.score==='waves' && music.serenePlayed && music.returnPlayed);
});

test('a short pause can have Deep Waves without incorrectly declaring a completed round',async()=>{
  const {ctx,pair,feed}=session(),commands=[];
  ctx.Direct.passage=cue=>{if(commands.at(-1)!==cue)commands.push(cue);return cue;};
  await ctx.engine.start({sound:true});
  pair();assert.equal(feed(6,0).cue,1);const resumed=feed(.93,.018);
  assert.equal(resumed.returning,0);assert.deepEqual(commands,[1,0]);
  ctx.engine.stop();
});

test('hardware silencing does not turn a live WebView stream into serene mode',async()=>{
  const {ctx,pair,feed,closed}=session();let silenced=false;
  ctx.Direct.micSilenced=()=>silenced;
  await ctx.engine.start({});pair();silenced=true;
  const b=feed(11,0);assert.equal(b.phase,'unavailable');assert.equal(b.cue,0);
  assert(!closed());silenced=false;assert.equal(feed(2,0).phase,'listening');ctx.engine.stop();
});

test('there is no false playing acknowledgment when sound is disabled or media output stalls',async()=>{
  for(const sound of [true,false]){
    const {ctx,pair,feed}=session();let calls=0;
    ctx.Direct.passage=()=>{calls++;return 0;};
    await ctx.engine.start({sound});pair();const gap=feed(7,0);
    assert.doesNotMatch(gap.output,/Deep Waves/);if(!sound)assert.equal(calls,0);
    ctx.engine.stop();
  }
});

test('speaker echo guard follows the Campfire switch, mute and world change without ending a set',async()=>{
  for(const headphones of [false,true]){
    const {ctx,feed,pair}=session(),open=ctx.openStillfieldMic;
    let shield;
    ctx.openStillfieldMic=async(...args)=>({...await open(...args),setPlayback:(playing,fire)=>{shield=playing&&fire;}});
    await ctx.engine.start({handsFree:true,campfire:true,sound:true,headphones});
    feed(.45);assert.equal(shield,!headphones);
    const count=pair().count;
    assert(ctx.engine.fireSound(false));feed(.1);assert.equal(shield,!headphones);
    assert.equal(feed(.4).count,count);assert.equal(shield,false);
    assert(ctx.engine.fireSound(true));feed(.1);assert.equal(shield,!headphones);
    assert(ctx.engine.campfire(false));feed(.4);assert.equal(shield,false);
    assert.equal(ctx.engine.fireSound(false),false);
    ctx.engine.stop();
  }
});

test('talking can move the flame tips without starting a set, a timer, or a gust',async()=>{
  const {ctx,feed,records}=session();
  await ctx.engine.start({handsFree:true,campfire:true});
  feed(.7);
  const talking=feed(.8,.026,'speech');
  assert(talking.fireRustle>.1);
  assert.equal(talking.heard,false);
  assert.equal(talking.count,0);
  assert.equal(talking.fireWind+talking.fireHeat+talking.fireCatch+talking.fireBed,0);
  const later=feed(8);
  assert.equal(later.campPhase,'breathing');
  assert(later.fireRustle<.001);
  assert.equal(later.fireQuiet+later.fireReturn,0);
  ctx.engine.stop();
  assert.equal(records().length,0);
});

test('campfire mode exposes only bounded fire signals, keeps counting, and restores waves cleanly',async()=>{
  const {ctx,feed,pair,audio}=session();
  assert(await ctx.engine.start({campfire:true,handsFree:true,sound:true}));
  const before=feed(.8,0);
  assert.equal(before.campfire,true);
  assert.equal(before.cue,0);
  assert(Number.isFinite(before.fireWind)&&Number.isFinite(before.fireHeat));
  pair();
  const gust=feed(.2,.026,'out');
  assert.equal(gust.campfire,true);assert(gust.fireWind>=0&&gust.fireWind<=1);
  const count=gust.count;assert(count>0);
  assert.equal(audio.length,0);
  assert.equal(ctx.engine.campfire(false),true);
  const restored=feed(1,0);
  assert.equal('campfire' in restored,false);
  assert.equal('fireWind' in restored,false);
  assert.equal(restored.count,count);
  ctx.engine.stop();
});

test('one-set observer is opt-in, excludes heart and raw audio, and follows the return cue',async()=>{
  const {ctx,feed,pair,hr}=session();
  assert.equal(ctx.engine.watchFire(true),false);
  await ctx.engine.start({handsFree:true,campfire:true,heart:true});
  assert(!('trace' in feed(.3)));
  assert(ctx.engine.watchFire(true));
  hr(93);
  const first=feed(.1);assert.equal(first.trace.length,20);
  assert.equal(first.trace[9],1);
  assert.deepEqual(Array.from(first.trace.slice(0,4)),[.0004,.003,.0018,'']);
  assert(!first.trace.some(x=>typeof x==='object'||x===93));
  pair();const dim=feed(9);
  assert.equal(dim.trace[11],'hold');assert(dim.trace[17]>.94);
  const inhale=feed(1.3,.014);assert.equal(inhale.trace[11],'recover');
  assert.equal(inhale.trace[12],true);assert(inhale.trace[18]>.4);
  assert.equal(feed(.1,null,'muted').trace[3],'missing');
  ctx.engine.watchFire(false);assert(!('trace' in feed(.2)));
  ctx.engine.stop();await ctx.engine.start({campfire:true,handsFree:true});
  assert(!('trace' in feed(.2)));ctx.engine.stop();
});

test('return sound does not blow the fire before the classifier accepts the inhale',async()=>{
  const {ctx,feed,pair}=session();
  await ctx.engine.start({handsFree:true,campfire:true});
  pair();feed(9);
  let peak=0,glow=0;
  for(let i=0;i<80;i++){
    const b=feed(1/60,.016);
    peak=Math.max(peak,b.fireWind);
    glow=Math.max(glow,b.fireReturn);
  }
  assert(peak<.01,'an unclassified recovery sound must not scatter the coals');
  assert(glow>.45);
  ctx.engine.stop();
});

test('campfire follows real segmenter through a short set, quiet coals and variable return',async()=>{
  const {ctx,feed,records,hr}=session(),commands=[];
  ctx.Direct.passage=cue=>{commands.push(cue);return cue;};
  assert(await ctx.engine.start({handsFree:true,campfire:true,heart:true}));
  const idle=feed(1);assert.equal(idle.fireBed,0);assert.equal(idle.fireQuiet,0);
  feed(.96,.013);feed(.32);
  const puff=feed(.88,.026,'out');
  assert(puff.fireWind>.15 && puff.fireBed>0);
  const settling=feed(.44);
  assert(settling.fireCatch<.15 && settling.fireQuiet===0);
  const caught=feed(.8);
  assert(caught.fireCatch>.15 && caught.fireQuiet===0);
  const ashes=feed(9);
  assert.match(ashes.top,/Serene/);assert.equal(ashes.filmSerial,0);
  assert(ashes.fireQuiet>.95 && ashes.fireWind<.01);
  assert.equal(puff.campPhase,'breathing');assert.equal(puff.campSeconds,puff.elapsed);
  assert.equal(ashes.campPhase,'serene');assert.equal(ashes.campSeconds,ashes.quietSeconds);
  hr(63);feed(.3);hr(86);const same=feed(.5);
  assert.equal(same.fireReturn,0);
  const inhale=feed(1.45,.016); assert(inhale.fireReturn>.35 && inhale.fireWind<.01);
  const held=feed(25);assert(held.fireReturn>.48 && held.fireReturn<.64 && held.fireGrowth===0);
  assert.equal(inhale.campPhase,'return');assert(inhale.campSeconds<1.6);
  assert.equal(held.campPhase,'hold');assert(held.campSeconds>24 && held.campSeconds<26);
  assert.equal(held.filmSerial,0);assert.equal(held.round,1);
  const release=feed(.9,.026,'out');assert.equal(release.campPhase,'release');
  const rest=feed(.6);assert.equal(rest.campPhase,'rest');assert.equal(rest.round,1);
  const first=feed(.82,.015);assert.equal(first.campPhase,'rest');assert.equal(first.round,1);
  feed(.3);feed(.93,.021,'out');feed(.4);
  const next=feed(.82,.015);assert.equal(next.round,2);assert.equal(next.count,2);
  assert.equal(next.fireGrowth,rest.fireGrowth);
  assert.equal(next.campPhase,'breathing');assert.equal(next.campSeconds,next.elapsed);
  assert(commands.every(c=>c===0));
  ctx.engine.stop();assert(records()[0].result.timing.breath.sets[0].returnQuiet>24);
});

test('one film per recognized set, regardless of sound, and none on missing input or preview', async()=>{
  for(const sound of [true,false]){
    const {ctx,feed,pair}=session(),api=ctx.engine;
    await api.start({handsFree:true,sound});
    assert.equal(feed(8,0).filmSerial,0);
    pair();
    assert.equal(feed(4,0).filmSerial,0);
    assert.equal(feed(1.1,0).filmSerial,1);
    assert.equal(feed(15,0).filmSerial,1);
    assert.equal(feed(1,.018).filmSerial,1);
    assert.equal(feed(6,0).filmSerial,1);
    assert.equal(feed(2,null,'muted').filmSerial,1);
    api.stop();feed(.1,0);
    await api.start({handsFree:true,sound});
    assert.equal(pair().filmSerial,0);
    assert.equal(feed(7,null,'muted').filmSerial,0);
    api.stop();await api.preview({});
    assert.equal(feed(6,0).filmSerial,0);
    api.stop();
  }
});

test('wave gate and gradual visual arrival keep the original clocks',async()=>{
  const {ctx,feed,pair,records}=session(),commands=[];
  ctx.Direct.passage=cue=>{if(commands.at(-1)!==cue)commands.push(cue);return cue;};
  await ctx.engine.start({handsFree:true});pair();
  assert.equal(feed(.86,0).still,0);
  const mid=feed(2.4,0);assert(mid.still>0 && mid.still<.5);
  assert.equal(feed(1,0).cue,0);assert.deepEqual(commands,[]);
  const entering=feed(.55,0);assert.equal(entering.cue,1);assert.match(entering.top,/Serene\s+0:05/);
  assert(entering.still>mid.still && entering.still<1);
  assert.equal(feed(4,0).still,1);
  const inhale=feed(1.45,.016);assert.equal(inhale.cue,1);
  assert(inhale.returning>0 && inhale.returning<.7);assert.match(inhale.top,/Return/);
  assert.equal(feed(1,0).cue,1);assert.equal(feed(.5,0).cue,2);
  assert.equal(feed(11,0).cue,2);
  const tail=feed(3,0);assert.equal(tail.cue,0);assert.match(tail.top,/Final hold\s+0:15/);
  assert.equal(feed(16,0).cue,0);assert.equal(feed(.9,.026,'out').cue,0);
  assert.equal(feed(8,0).cue,0);assert.deepEqual(commands,[1,2,0]);
  assert.equal(feed(.82,.015).round,2);ctx.engine.stop();
  assert(records()[0].result.timing.breath.sets[0].returnQuiet>31);
});

test('early release fades Return, and a short pause never triggers either cue',async()=>{
  const {ctx,feed,pair}=session(),commands=[];
  ctx.Direct.passage=cue=>{if(commands.at(-1)!==cue)commands.push(cue);return cue;};
  await ctx.engine.start({handsFree:true});pair();
  feed(3.75,0);pair();assert.deepEqual(commands,[]);
  feed(9,0);feed(1,.013);assert.equal(feed(3,0).cue,2);
  assert.equal(feed(.9,.026,'out').cue,0);
  assert.deepEqual(commands,[1,2,0]);ctx.engine.stop();
});

test('Direct shows confident directions, a neutral ambiguous breath and actual reversed control',async()=>{
  for(const reverseDirections of [false,true]){
    const {ctx,feed,records}=tappedSession(true);
    await ctx.engine.start({handsFree:true,reverseDirections});
    const first=feed(.85,.023,'out');assert.match(first.top,reverseDirections?/^In /:/^Out /);
    feed(.43,0);
    const next=feed(.95,.017,'in');assert.match(next.top,reverseDirections?/^Out /:/^In /);
    assert(reverseDirections?first.fill>next.fill:first.fill<next.fill);
    ctx.engine.stop();assert.equal(records()[0].options.reverseDirections,reverseDirections);
  }
  const {ctx,feed}=session();const open=ctx.openStillfieldMic;
  ctx.openStillfieldMic=async()=>{const m=await open();const read=m.frame;
    m.frame=()=>({...read(),low:read().level,high:read().level});return m;};
  await ctx.engine.start({});assert.match(feed(.8,.019).top,/^Breath /);
  assert.match(feed(6,0).top,/Estimated/);ctx.engine.stop();
});

test('only a fresh falling band trend softens quiet coals through the actual chart pipeline',async()=>{
  async function replay(samples){
    const {ctx,hr,feed,pair}=session();
    assert(await ctx.engine.start({handsFree:true,campfire:true,heart:true}));
    pair();pair();
    feed(.18);
    let output;
    for(const bpm of samples){hr(bpm);output=feed(1);}
    const expired=feed(11);
    ctx.engine.stop();
    return {soft:output.fireSoft,expired:expired.fireSoft,
      state:[output.count,output.round,output.fireQuiet,output.fireReturn,output.fireHeat]};
  }
  const up=await replay([70,71,72,73,74,75,76,77,78,79,80,81]);
  const down=await replay([91,91,90,90,90,89,87,82,80,77,73,72]);
  assert.equal(up.soft,0);assert(down.soft>.18);
  assert(down.expired<down.soft*.17);
  assert.deepEqual(up.state,down.state);
});
test('a calibrated inward sound gathers and a following outward sound fans the fire',async()=>{
  const {ctx,feed}=tappedSession(true);
  assert(await ctx.engine.start({handsFree:true,campfire:true,mouth:true}));
  feed(.6);ctx.engine.watchFire(true);
  const inward=feed(.8,.014,'in');
  feed(.28);
  const outward=feed(.9,.021,'out');
  assert.equal(inward.trace[6],'in');assert.equal(outward.trace[6],'out');
  assert(inward.fireDraw>.35 && inward.fireWind<.05);
  assert(outward.fireWind>.52 && outward.fireDraw<.12);
  ctx.engine.stop();
});

test('Campfire closes the set on release, persists both pauses, and does not invent a next set',async()=>{
  for(const calibrated of [false,true]){
    const {ctx,feed,hr,records,pair}=tappedSession(calibrated);
    assert(await ctx.engine.start({handsFree:true,campfire:true,heart:true,guide:true}));
    feed(1);
    pair();hr(78);feed(.4);pair();
    let b=feed(9);assert.equal(b.campPhase,'serene');assert(!b.pace);
    hr(65);feed(.6);
    b=feed(1.2,.015);assert.equal(b.campPhase,'return');
    hr(77);feed(.42,.015);
    b=feed(6.7);assert.equal(b.campPhase,'hold');assert(!b.pace);
    hr(82);b=feed(.33);assert.equal(b.pulse.phase,'hold');
    assert(Math.abs(b.campSeconds-7)<.12);
    b=feed(.7,.026,'out');assert.equal(b.campPhase,'release');
    hr(74);b=feed(.27,.026,'out');assert.equal(b.pulse.phase,'release');
    b=feed(.6);assert.equal(b.campPhase,'rest');assert.equal(b.count,2);
    const recovered=records();
    assert.equal(recovered.length,1);assert.equal(recovered[0].status,'interrupted');
    assert.equal(recovered[0].result.timing.breath.sets[0].completed,true);
    hr(67);b=feed(.6);assert.equal(b.pulse.phase,'rest');
    const end=b.elapsed-b.campSeconds;
    b=feed(2.4,.02,'speech');assert.equal(b.campPhase,'rest');
    b=feed(10);assert.equal(b.campPhase,'rest');assert.equal(b.round,1);
    ctx.engine.stop();
    assert.equal(records().length,1);assert.equal(records()[0].id,recovered[0].id);
    assert.equal(records()[0].status,'complete');
    const timing=records()[0].result.timing,s=timing.breath.sets[0],h=timing.heart.sets[0];
    assert.equal(timing.breath.sets.length,1);assert.equal(s.completed,true);
    assert.equal(s.breaths,2);assert(Math.abs(s.releasedAt-end)<.16);
    assert(Math.abs(s.recoveryAt-(end-7-1.62-.97))<.2);
    assert(s.quiet>9 && s.quiet<10.5);assert(Math.abs(s.returnQuiet-7)<.15);
    assert.deepEqual([h.serene.min,h.returnInhale.min,h.finalHold.min,h.release.min,h.rest.min],[65,77,82,74,67]);
    assert.equal(h.return.min,77);
  }
});

test('Campfire cannot relabel a second recognized inhale as the closing exhale',async()=>{
  const {ctx,feed,pair,records}=tappedSession(true);
  await ctx.engine.start({handsFree:true,campfire:true});
  feed(.6);pair();feed(10);feed(1.05,.014);
  assert.equal(feed(2).campPhase,'hold');
  const another=feed(.8,.014);
  assert.equal(another.campPhase,'hold');
  assert.equal(feed(1.7).campPhase,'hold');
  feed(.8,.023,'out');assert.equal(feed(.65).campPhase,'rest');
  assert.equal(feed(1.4,.016,'in').round,1);
  assert.equal(feed(8).campPhase,'rest');
  assert.equal(feed(.87,.014).campPhase,'rest');
  ctx.engine.stop();
  assert.equal(records()[0].result.timing.breath.sets.length,1);
});

test('Campfire marks sustained single-channel recovery as estimated and saves a quiet release',async()=>{
  const {ctx,feed,records}=session();
  await ctx.engine.start({handsFree:true,campfire:true,hear:'single'});
  feed(.5);feed(.9,.011);feed(9);feed(1.4,.012);
  const hold=feed(4);assert.equal(hold.campPhase,'hold');assert(hold.campEstimated);
  const out=feed(.81,.005,'out');assert.equal(out.campPhase,'release');
  const rest=feed(.7);assert.equal(rest.campPhase,'rest');assert(rest.campEstimated);
  ctx.engine.stop();const b=records()[0].result.timing.breath.sets[0];
  assert(b.completed&&b.estimated);assert(Math.abs(b.returnQuiet-4)<.15);
});

test('interrupted release and microphone loss never save a false completion',async()=>{
  const {ctx,feed,pair,records}=tappedSession(true);
  await ctx.engine.start({handsFree:true,campfire:true});
  feed(.5);pair();feed(10);feed(1.2,.015);feed(3);
  assert.equal(feed(.64,.02,'out').campPhase,'release');
  feed(1.2,null,'suspended');
  const b=feed(2);assert.notEqual(b.campPhase,'rest');
  ctx.engine.stop();
  const s=records()[0].result.timing.breath.sets;
  assert.equal(s.length,1);assert(!s[0].completed);
});

test('Campfire guide follows the opening sound and fades without gating detection',async()=>{
  const {ctx,feed,pair}=session();
  await ctx.engine.start({handsFree:true,campfire:true,guide:true});
  feed(.6);const start=feed(.86,.013);
  assert(start.pace.progress>0 && start.pace.opacity>.7);
  feed(.3);feed(.8,.024,'out');feed(.4);
  pair();pair();const mid=feed(.75,.018);
  assert(mid.pace.opacity<start.pace.opacity);
  feed(.4);feed(.9,.026,'out');feed(.4);pair();
  const next=feed(.8,.015);
  assert(next.count>=5);assert(!next.pace);assert.equal(next.campPhase,'breathing');
  ctx.engine.stop();
});

test('Campfire ignores voices and hardware silence, and records an unfinished recovery without a release',async()=>{
  const {ctx,feed,pair,records}=tappedSession(true);
  await ctx.engine.start({handsFree:true,campfire:true});
  feed(1);pair();feed(10);feed(1.2,.016);
  assert.equal(feed(2).campPhase,'hold');
  for(const [duration,level,type] of [[1.1,.021,'speech'],[3,.0004],[.085,.024,'out'],[2,.0004],[1.8,0]]){
    const b=feed(duration,level,type);
    assert(!['release','rest'].includes(b.campPhase));assert.equal(b.round,1);
  }
  ctx.engine.stop();
  const s=records()[0].result.timing.breath.sets;
  assert.equal(s.length,1);assert(!s[0].completed);assert.equal(s[0].releasedAt,null);
});

// Replays include both the starting HUD and the saved record. A speech block
// can mask the end of a stroke even when the onset was completely audible.
test('Ember Tide follows the first complete cycle after rest without a two-count jump',async()=>{
  for(const calibrated of [true,false]){
    const {ctx,feed,records,hr}=tappedSession(calibrated);
    assert(await ctx.engine.start({handsFree:true,campfire:true,heart:true}));
    feed(.55);
    const cycle=()=>{feed(.65,.015,'in');feed(.28);feed(.66,.024,'out');return feed(.47);};
    for(let i=1;i<=5;i++)assert.equal(cycle().count,i);
    assert.equal(feed(13.7).campPhase,'serene');
    const arrival=feed(1.05,.012);assert.equal(arrival.campPhase,'return');
    const hold=feed(25.74);assert.equal(hold.campPhase,'hold');
    assert.equal(hold.count,5);assert(Math.abs(hold.campSeconds-25.74)<.12);
    feed(.7,.02,'out');const done=feed(2.1);
    assert.deepEqual([done.campPhase,done.round,done.count],['rest',1,5]);
    hr(72);feed(.35);
    const first=cycle();
    assert.deepEqual([first.campPhase,first.round,first.count],['breathing',2,1]);
    hr(76);feed(.25);
    for(let i=2;i<=4;i++)assert.equal(cycle().count,i);
    feed(8);feed(.9,.011);feed(3);feed(.63,.021,'out');
    assert.equal(feed(1).campPhase,'rest');
    const third=cycle();assert.deepEqual([third.round,third.count],[3,1]);
    ctx.engine.stop();
    const t=records()[0].result.timing;
    assert.equal(t.breath.breaths,10);
    assert.deepEqual(Array.from(t.breath.sets,s=>[s.round,s.breaths,!!s.completed]),[[1,5,true],[2,4,true],[3,1,false]]);
    assert.equal(t.heart.sets.find(s=>s.round===1).rest.min,72);
    assert.equal(t.heart.sets.find(s=>s.round===2).breathing.min,76);
  }
});
test('a masked return ending recovers on clean quiet, never on speech or mic loss',async()=>{
  for(const [level,type] of [[.019,'speech'],[null,'suspended'],[0,'zeros']]){
    const {ctx,feed,pair,records}=tappedSession(true);
    await ctx.engine.start({handsFree:true,campfire:true});
    feed(.6);pair();feed(12);
    assert.equal(feed(.95,.013).campPhase,'return');
    const gap=feed(1.45,level,type);
    assert(!['hold','release','rest'].includes(gap.campPhase));
    assert.equal(gap.count,1);
    const hold=feed(2.4);
    assert.equal(hold.campPhase,'hold',type);assert(hold.campEstimated);
    assert(hold.campSeconds>1.8 && hold.campSeconds<2.6);
    feed(.8,.019,'out');
    const rest=feed(.8);
    assert.deepEqual([rest.campPhase,rest.count],['rest',1]);
    ctx.engine.stop();
    const b=records()[0].result.timing.breath;
    assert.equal(b.breaths,1);assert.equal(b.sets.length,1);
    assert(b.sets[0].completed && b.sets[0].estimated);
    assert(b.sets[0].returnQuiet<2.6 && b.sets[0].returnQuiet>1.8);
  }
});
test('a short unclassified recovery has a quiet fallback and a soft release closes it once',async()=>{
  const {ctx,feed,pair,records}=session();
  await ctx.engine.start({handsFree:true,campfire:true,hear:'single'});
  feed(.6);feed(.83,.02);feed(12);
  assert.equal(feed(.29,.012).campPhase,'return');
  const hold=feed(4);assert.equal(hold.campPhase,'hold');assert(hold.campEstimated);
  feed(.75,.00255,'out');const rest=feed(.9);
  assert.equal(rest.campPhase,'rest');assert.equal(rest.count,1);
  feed(1.4,.022,'speech');feed(1.1);assert.equal(feed(.8,.012).round,1);
  const resumed=feed(.5);assert.deepEqual([resumed.round,resumed.count],[2,1]);
  ctx.engine.stop();const b=records()[0].result.timing.breath;
  assert.equal(b.breaths,2);assert(b.sets[0].completed&&b.sets[0].estimated);
});
test('Campfire keeps the completed set visible through silence, a solitary sigh and a dead mic',async()=>{
  const {ctx,feed,pair,records}=tappedSession(true);
  await ctx.engine.start({handsFree:true,campfire:true});
  feed(.8);pair();pair();feed(9);feed(1.1,.015);feed(3);feed(.9,.02,'out');feed(1);
  for(const f of [[.85,.012],[1.2,.018,'speech'],[.7,null,'muted'],[2],[.6,.02,'out'],[8]]){
    const b=feed(...f);assert.deepEqual([b.round,b.count,b.campPhase],[1,2,'rest']);
  }
  ctx.engine.stop();
  assert.equal(records()[0].result.timing.breath.sets.length,1);
});

test('a return lost in a mic gap stays in Serene until a fresh stroke, with no count added', async()=>{
  const {ctx,feed,pair,records}=tappedSession(true);
  await ctx.engine.start({handsFree:true,campfire:true});
  feed(.6);pair();pair();
  assert.equal(feed(9).campPhase,'serene');
  const muted=feed(6.7,null,'muted');
  assert.deepEqual([muted.campPhase,muted.count],['serene',2]);
  assert.equal(feed(1.5).campPhase,'serene');
  assert.equal(feed(.88,.017).campPhase,'return');
  const hold=feed(2.4); assert.equal(hold.campPhase,'hold');assert(hold.campEstimated);
  feed(.8,.02,'out');assert.equal(feed(.8).campPhase,'rest');
  ctx.engine.stop();const b=records()[0].result.timing.breath;
  assert.equal(b.breaths,2);assert(b.sets[0].completed&&b.sets[0].estimated);
  assert(b.sets[0].quiet<11.2 && b.sets[0].quiet>10);
  assert.deepEqual(Array.from(b.phaseEvents,e=>e.event),['hold-start','mic-lost','mic-back','hold-end','recovery-end','release-start','round-end','release-end']);
  assert(b.phaseEvents.every(e=>e.count===2&&Number.isFinite(e.at)));
});
test('reversed colour after a long pause needs a sustained return before an estimated hold',async()=>{
  const {ctx,feed,pair,records}=tappedSession(true);
  await ctx.engine.start({handsFree:true,campfire:true});
  feed(.6);pair();feed(12);
  assert.equal(feed(.29,.012,'out').campPhase,'serene');
  assert.equal(feed(.85).campPhase,'serene');
  const arrival=feed(1.08,.015,'out');
  assert.deepEqual([arrival.campPhase,arrival.count,arrival.campEstimated],['return',1,true]);
  const h=feed(5.2);
  assert.equal(h.campPhase,'hold');assert(Math.abs(h.campSeconds-5.2)<.15);
  feed(.84,.018,'out');const done=feed(.8);
  assert.deepEqual([done.campPhase,done.count],['rest',1]);
  ctx.engine.stop();
  const b=records()[0].result.timing.breath;
  assert.equal(b.micStats.returns,1);assert.equal(b.sets.length,1);assert(b.sets[0].estimated);
});
test('soft inward noise, clicks and a broken release cannot close or split a set',async()=>{
  const {ctx,feed,pair,records}=tappedSession(true);
  await ctx.engine.start({handsFree:true,campfire:true});
  feed(.65);pair();feed(9);feed(1,.016);feed(4);
  for(const f of [[.28,.0026,'out'],[.7],[.7,.00255,'in'],[.8],[.9,.015,'speech'],[2.2]]){
    assert.equal(feed(...f).campPhase,'hold');
  }
  assert.equal(feed(.7,.018,'out').campPhase,'release');
  feed(.65,null,'muted');
  assert.equal(feed(2).campPhase,'hold');
  assert.equal(feed(.87,.00255,'out').campPhase,'release');
  assert.equal(feed(.8).campPhase,'rest');
  ctx.engine.stop();const b=records()[0].result.timing.breath;
  assert.equal(b.sets.length,1);assert(b.sets[0].completed&&b.sets[0].estimated);
  assert.equal(b.phaseEvents.filter(e=>e.event==='round-end').length,1);
});

test('two rapid sets count paired mouth sounds even when their apparent directions coincide or reverse',async()=>{
  for(const first of ['in','out'])for(const second of ['in','out'])for(const gap of [.06,.26]){
    const {ctx,feed,records}=tappedSession(true);
    await ctx.engine.start({handsFree:true,campfire:true});
    feed(.8);
    for(const set of [1,2]){
      for(let count=1;count<=4;count++){
        feed(.58,.015,first);feed(gap);feed(.56,.022,second);
        const b=feed(.27);
        assert.deepEqual([b.round,b.count],[set,count],first+' / '+second+' at '+gap);
      }
      feed(11);feed(1,.018);feed(10);feed(.68,.012,'out');
      assert.equal(feed(1).campPhase,'rest');
    }
    ctx.engine.stop();
    const b=records()[0].result.timing.breath;
    assert.equal(b.breaths,8);assert.equal(b.sets.length,2);
    assert(b.sets.every(s=>s.breaths===4&&s.completed));
  }
});
