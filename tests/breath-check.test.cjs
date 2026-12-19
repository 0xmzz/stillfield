'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
require('../public/breath-rounds.js');
require('../public/breath-phases.js');
const {createLiveBreath}=require('../public/live-breath.js');
const Check=require('../public/breath-check.js');
require('../public/breath-check-session.js');
const Session=globalThis.StillfieldCheckSession;
const store=new Map();
globalThis.localStorage={getItem:k=>store.get(k),setItem:(k,v)=>store.set(k,v),removeItem:k=>store.delete(k)};

function frame(i,flat=false) {
  const level=[.009,.022,.046,.047][i]||.0003;
  const shape=[[-4,-2,3,7,-4,0],[4,2,-3,-7,4,0],[-8,-5,0,9,4,0],[8,5,0,-9,-4,0]][i];
  return {level,on:.003,off:.0018,low:level*(flat?.33:[.15,.42,1.3,1.3][i]||.1),
    high:level*(flat?.38:[.78,.26,.23,.23][i]||.1),shape:flat?null:shape};
}
function calibration(glitch){
  store.clear();
  const e=createLiveBreath(),session=Session.create({sound:true,share:false});
  e.start();
  for(let n=0;n<63*60+2;n++){
    const t=n/60,x=t-3,a=x%5,route=Math.floor(x/15)%2===0?0:2;
    const type=a>.06&&a<2?route:a>2.32&&a<4.64?route+1:-1;
    const sample=frame(type,glitch==='uniform');
    if(glitch==='inverted'&&x>=30&&type!==-1)Object.assign(sample,frame(type^1));
    if(glitch==='lost'&&n===2400)session.interrupt();
    if(glitch==='quiet'&&x>=30)Object.assign(sample,frame(-1));
    session.step(t,sample,null,e);
    if(session.report())break;
  }
  return session.report();
}
test('guided fit separates two loud mouth sounds by spectrum and persists only aggregate templates',()=>{
  const report=calibration();
  assert.equal(report.usable,true);
  assert.equal(report.saved,true);
  assert.equal(report.acoustic,1);
  assert.equal(report.micCount,6);
  assert.equal(report.mouthIn,1);assert.equal(report.noseOut,1);
  const p=Check.read({sound:true});
  assert.equal(Check.read({sound:true,score:'classic'}),null);
  assert.equal(Check.read({sound:true,mixCode:'45678'}),null);
  assert.equal(p.blocks[0].length,9);
  assert.equal(Check.read({headphones:true}),null);
  assert.equal(Check.read({sound:false}),null);
  assert.equal(Check.read({hear:'single'}),null);
  assert.equal(Check.classify(p,[2.28,-12.76,21.7,...frame(2).shape]),1);
  assert.equal(Check.classify(p,[2.28,-12.76,21.7,...frame(3).shape]),-1);
  assert.equal(store.size,2);
  assert(!JSON.stringify([...store.values()]).includes('"input":'));
  const e=createLiveBreath({profile:p});e.start();
  let time=0;
  for(let i=0;i<8;i++){
    let b;
    for(let n=0;n<60;n++)b=e.update(time+=1/60,frame(2+i%2));
    assert.equal(b.direction,i%2===0?'in':'out');
    for(let n=0;n<18;n++)e.update(time+=1/60,frame(-1));
  }
  assert.equal(e.summary().breaths,4);
  Check.reset({sound:true});assert.equal(Check.read({sound:true}),null);
});
for(const issue of ['inverted','lost','uniform','quiet']){
  test('no saved mic profile on '+issue+' input, even when the expected order is guessable',()=>{
    const r=calibration(issue);
    assert.equal(r.saved,false);
    assert.equal(Check.read({sound:true}),null);
  });
}
test('later rib comparison pairs starts, detects plateaus, checks excursion and rejects missed movement',()=>{
  const rows=[];
  for(let i=0;i<850;i++){
    const t=i*.05,b=i%140,v=b<30?1:b<70?0:b<100?-1:0;
    const pos=Math.min(1,b/30,Math.max(0,(100-b)/30))*(i%280>=140?1:.75);
    rows.push({t,r:v,rise:b===3,pos,m:v,mRise:b===4,base:0,baseRise:false,fill:pos});
  }
  const scores=Check.assess(rows,rows,{});
  assert.equal(scores.accept,true);
  assert.equal(scores.onsetError,.05);
  assert.equal(scores.depthAgreement,1);
  assert(scores.pauseMatches>=9);
  assert.equal(scores.extraQuiet,0);
  assert.equal(Check.assess(rows,rows.map(r=>({...r,r:null})),{}).accept,false);
});
test('timer follows any set length and logs both gaps when the wearer releases',()=>{
  for(const size of [1,5,10,20,30]){
    const e=createLiveBreath();e.start();
    let t=0,b;
    function run(s,i){for(let n=0;n<Math.round(s*60);n++)b=e.update(t+=1/60,frame(i));return b;}
    run(.32,-1);
    for(let j=0;j<size;j++){run(.9,0);run(.32,-1);run(.8,1);run(.25,-1);}
    assert.equal(run(.4,-1).gapLabel,'after out');
    assert.equal(run(9,-1).count,size);
    assert.equal(run(.84,0).phase,'return');
    assert.equal(run(15,-1).gapLabel,'after return');
    assert.equal(e.summary().sets[0].returnQuiet,15);
    run(.92,1);run(.4,-1);run(.88,0);run(.35,-1);
    const sets=e.summary().sets;
    assert.deepEqual(sets.map(r=>r.breaths),[size,1]);
    assert(Math.abs(sets[0].quiet-9.65)<.1);
    assert(Math.abs(sets[0].returnQuiet-15)<.1);
    assert(sets[0].signalPercent>0&&sets[0].signalPercent<=100);
  }
});
