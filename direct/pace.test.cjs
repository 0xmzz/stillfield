'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const Pace=require('./pace.js');
const sound=(patch={})=>({active:true,ever:true,personal:true,directionKnown:true,
  direction:'out',level:.55,fill:.18,phase:'flow',roundPhase:'breathe',...patch});
const sample=(p,start,b,taps)=>[0,.04,.08,.12].map((dt,i)=>p.update(start+dt,{...b,onset:i===0},taps)).at(-1);

test('silence cannot start a cycle or announce an inhale',()=>{
  const p=Pace.create();
  for(let i=0;i<500;i++){
    const a=p.update(i/10,sound({active:false,ever:false,phase:'listening'}));
    assert.equal(a.direction,'unknown');assert.equal(a.pace,null);
  }
});
test('a clock never changes a long exhale and the meter follows live levels',()=>{
  const p=Pace.create();
  assert.equal(sample(p,1,sound()).direction,'out');
  for(let i=1;i<=360;i++){
    const level=(i%20)/20,a=p.update(1.12+i/30,sound({level}));
    assert.equal(a.direction,'out');assert.equal(a.pace.progress,level);
  }
  assert.equal(p.update(13.16,sound({active:false})).pace,null);
});
test('generic hiss, alternation and weak or conflicting profile evidence are neutral',()=>{
  const p=Pace.create();
  for(const [b,t] of [[sound({personal:false}),{}],[sound({directionKnown:false}),{}],
    [sound(),{profileAgrees:false}],[sound(),{paired:true,match:null}]]){
    const a=sample(p,0,b,t);
    assert.equal(a.direction,'unknown');assert.equal(a.pace.direction,'unknown');
    assert.equal(a.evidence,'signal');assert(a.pace.progress>0);
  }
});
test('one frame cannot flip the label, and a conflict is neutral until a new acoustic onset',()=>{
  const p=Pace.create();
  assert.equal(sample(p,2,sound()).direction,'out');
  for(const [i,direction] of ['in','out','in','in','in','in'].entries())
    assert.equal(p.update(2.15+i*.04,sound({direction})).direction,'unknown');
  assert.equal(sample(p,2.4,sound({direction:'in'})).direction,'in');
});
test('strong fast onsets follow the wearer without imposing a minimum cycle length',()=>{
  const p=Pace.create();
  for(let i=0;i<10;i++){
    const d=i%2?'out':'in',a=sample(p,i*.34,sound({direction:d}));
    assert.equal(a.direction,d);assert.equal(a.pace.direction,d);
  }
});
test('a deliberate correction wins immediately and lasts through the marked sound',()=>{
  const p=Pace.create();sample(p,0,sound());
  assert.equal(p.update(.15,sound(),{direction:'in'}).direction,'in');
  for(let i=1;i<200;i++)assert.equal(p.update(.15+i/40,sound()).direction,'in');
  assert.equal(p.update(5.2,sound({active:false})).pace,null);
  assert.equal(sample(p,5.4,sound()).direction,'out');
});
test('a current pair can orient the display without changing a raw detector snapshot',()=>{
  const p=Pace.create(),b=Object.freeze(sound({personal:false}));
  const a=sample(p,1,b,{paired:true,match:'in'});
  assert.equal(a.direction,'in');assert.equal(a.evidence,'pair');assert.equal(b.direction,'out');
});
test('Serene, speech, mic loss, recovery, preview and single-sound mode clear the previous label',()=>{
  for(const patch of [{cue:1},{returning:true},{roundPhase:'recover'},{phase:'unavailable'},
      {interference:true},{digitalQuiet:true},{preview:true},{single:true}]){
    const p=Pace.create();sample(p,1,sound(),{direction:'in'});
    const blocked=p.update(1.2,sound(patch));
    assert.equal(blocked.pace,null);assert.equal(blocked.direction,'unknown');
    assert.equal(p.update(1.26,sound()).direction,'unknown');
  }
});
test('time jumps and quiet gaps reset a correction without generating an opposite cue',()=>{
  const p=Pace.create();sample(p,1,sound(),{direction:'in'});
  assert.equal(p.update(4,sound()).direction,'unknown');
  assert.equal(p.update(.1,sound()).direction,'unknown');
  assert.equal(p.update(.2,sound({active:false})).pace,null);
});
