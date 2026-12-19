'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
require('../public/breath-rounds.js');
require('../public/breath-phases.js');
const {createLiveBreath,reference,phraseAt}=require('../public/live-breath.js');
const {createDetector}=require('../public/breath-input.js');

function rig(opts={},fps=72){
  const e=createLiveBreath(opts);
  let t=0,drops=0;
  function feed(seconds,level=.0004,type='in',rib=null){
    let out;
    for(let i=0;i<Math.round(fps*seconds);i++){
      const frame=level===null?null:{level,on:.003,off:.0018,low:level*(type==='in'?.12:3),high:level*(type==='in'?.7:.09)};
      out=e.update(t+=1/fps,frame,rib&&{...rib,onset:!!rib.onset&&i===0});
      if(out.drop)drops++;
    }
    return out;
  }
  function pair(){
    feed(.96,.013);feed(.32);feed(.88,.026,'out');return feed(.34);
  }
  function sync(){
    e.start();feed(.4);pair();pair();return pair();
  }
  return {e,feed,pair,sync,drops:()=>drops};
}
test('each phrase starts softly, resolves and ends within a fixed musical window',()=>{
  assert.equal(phraseAt(null,0),null);
  assert.equal(phraseAt('out',-1),null);
  for(const kind of ['in','out']){
    assert.equal(phraseAt(kind,0).bloom,0);
    assert(phraseAt(kind,.59).bloom>.98);
    assert.equal(phraseAt(kind,.88).resolve,1);
    assert(phraseAt(kind,2.4).bloom<.4);
    for (const tail of [.01,1.3,30]) assert.equal(phraseAt(kind,3.43,tail),null);
  }
});
test('long quiet cannot retrigger music and an incoming breath replaces the phrase',()=>{
  const {sync,feed,drops}=rig();
  assert.equal(sync().phrase.out,true);
  assert.equal(feed(120).phrase,null);
  assert.equal(drops(),3);
  const next=feed(.73,.011);
  assert.equal(next.phrase.out,false);
  assert(next.phrase.bloom>.80);
  assert.equal(feed(14).phrase,null);
  assert.equal(drops(),3);
});
test('signal loss clears the phrase and activity never bleeds into a new session',()=>{
  const {sync,feed,e}=rig();
  assert(sync().phrase);
  assert.equal(feed(.3,null).phrase,null);
  e.start();
  assert.equal(feed(.2).phrase,null);
});
test('preflight moves instantly and never counts a breath, a click or an initial silence',()=>{
  const {e,feed}=rig();
  assert(feed(.075,.019).level>.45);
  assert(!feed(.3).prepared);
  assert(feed(.6,.015).prepared);
  assert.equal(e.summary().breaths,0);
  e.start();
  assert.equal(feed(8).phase,'listening');
  feed(.07,.1);
  assert.equal(feed(2).total,0);
});
test('three matched pairs sync direction and count each release once',()=>{
  const {e,sync,feed,drops}=rig();
  const b=sync();
  assert.equal(b.mode,'learned');
  assert.equal(b.sync,3);
  assert.equal(b.total,3);
  assert.equal(drops(),3);
  assert(Math.abs(b.cycle-2.5)<.1);
  assert(Math.abs(b.tail-.88)<.2);
  assert.equal(feed(.7,.012).direction,'in');
  feed(.3);
  assert.equal(feed(.75,.018,'out').direction,'out');
  assert.equal(drops(),4);
  assert.equal(e.summary().breaths,4);
});
test('mic fill scales against prior sustained sounds and expands on the following cycle',()=>{
  const {sync,feed}=rig();
  sync();
  const small=feed(.42,.013).fill;
  const bigger=feed(.52,.013).fill;
  assert(small>.21&&small<.6);
  assert(bigger>.8);
  feed(.85,.019);feed(.4);
  const released=feed(.98,.026,'out');
  assert(released.fill<.2);
  feed(.38);
  assert(feed(.94,.013).fill<bigger*.75);
});
for (const fps of [30,72,90]){
  test('a louder returning inhale and softer release stay in the same set at '+fps+' fps',()=>{
    const {e,feed,sync,pair,drops}=rig({},fps);
    sync();pair();
    const q=feed(8);
    assert.equal(q.phase,'quiet');
    assert(Math.abs(q.quietSeconds-8.34)<.1);
    const back=feed(1,.052,'out');
    assert.equal(back.phase,'return');
    assert.equal(back.direction,'in');
    assert.equal(back.total,4);
    feed(2.1);
    const out=feed(.95,.01,'in');
    assert.equal(out.direction,'out');
    assert.equal(out.total,4);
    assert.equal(drops(),5);
    feed(.35);feed(.88,.013);
    const s=e.summary();
    assert.deepEqual(s.sets.map(row=>row.breaths),[4,1]);
    assert.equal(s.breaths,5);
    assert(Math.abs(s.sets[0].quiet-8.34)<.12);
    assert(Math.abs(s.sets[0].returnQuiet-2.1)<.12);
  });
}
test('quiet after a recognized inhale or a brief gap does not split a set',()=>{
  const {sync,feed,pair,e}=rig();
  sync();feed(.8,.013);feed(9);feed(.76,.026,'out');feed(7.43);pair();
  assert.equal(e.summary().rounds,1);
  assert.equal(e.summary().breaths,5);
  assert.equal(e.summary().sets[0].quiet,null);
});
test('one audible event per breath avoids spurious direction and double counting',()=>{
  const {e,feed,drops}=rig({hear:'single'});
  e.start();
  for(let i=0;i<5;i++){
    const b=feed(.65,.02);
    assert.equal(b.direction,'unknown');
    feed(1.3);
  }
  assert.equal(e.summary().breaths,5);
  assert.equal(drops(),5);
  assert.equal(e.summary().meanIn,null);
});
test('a disconnect or interruption cannot turn elapsed time into a tracked gap',()=>{
  const {e,feed,sync}=rig();
  sync();feed(6);
  const lost=feed(3,null);
  assert.equal(lost.phase,'unavailable');
  assert.equal(lost.quietSeconds,0);
  assert.equal(feed(3).phase,'listening');
  e.interrupt();
  const back=feed(.76,.014);
  assert.equal(back.round,1);
  assert.equal(back.count,4);
  assert.equal(e.summary().losses,1);
  assert.equal(e.summary().sets[0].quiet,null);
});
test('rib motion takes priority over two simultaneous mic sounds',()=>{
  const {feed,e,drops}=rig();
  e.start();
  const move={available:true,depth:.89,fill:.67,phase:'expanding',onset:true};
  const b=feed(.65,.009,'in',move);
  assert.equal(b.source,'ribs');
  assert.equal(b.count,1);
  assert(Math.abs(b.fill-.67)<.02);
  feed(.5,.0004,'in',{...move,phase:'steady',onset:false});
  feed(.62,.016,'out',{...move,depth:.1,fill:.12,onset:false,phase:'releasing'});
  assert.equal(e.summary().breaths,1);
  assert.equal(drops(),1);
  assert.equal(feed(.4).source,'mic');
});
test('history only learns release timing from recent comparable sets without signal loss',()=>{
  const o={mode:'breathe',kind:'xr',side:null,hear:'both',headphones:true};
  const row=(typical,changes={},losses=0,breaths=4)=>({options:{...o,...changes},status:'complete',
    result:{timing:{breath:{losses,sets:[{typical,breaths,quiet:42}]}}}});
  const records=[row(9,{side:'left'}),row(7,{kind:'flat'}),row(5,{},1),row(6,{},0,2),
    row(3,{headphones:false}),{...row(6),status:'interrupted'}];
  assert.equal(reference(records,o),null);
  records.push(row(.91),row(1.26),row(1.16));
  const tail=reference(records,o);
  assert.equal(tail,1.16);
  const {e,feed}=rig();
  e.start(tail);assert.equal(feed(.3).tail,tail);
});
test('sustained room sound below an elevated initial baseline restores subtle breath sensitivity',()=>{
  const detector=createDetector({live:true,attackFloor:.00065,attackRatio:1.75});
  for(let i=0;i<=40;i++)detector.sample(.006,i*20);
  detector.sample(.00045,820);
  assert(detector.thresholds().on>.006);
  for(let i=42;i<57;i++)detector.sample(.00043,i*20);
  assert(detector.thresholds().on<.0015);
});
