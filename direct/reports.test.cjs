'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const reports=require('./reports.js');
const Pulse=require('./pulse.js');
function memory(){
  const m=new Map();
  return {get length(){return m.size;},key:i=>Array.from(m.keys())[i],setItem:(k,v)=>m.set(k,v),
    removeItem:k=>m.delete(k),getItem:k=>m.get(k)??null};
}
function session(n){
  return {id:'r'+n,options:{mode:'breathe'},status:'complete',result:{elapsed:104,timing:{
    heart:{sets:[{round:1,breathing:{min:70,max:99},serene:{min:56,max:71},return:{min:64,max:103}}]},
    breath:{soundsMatched:5,sets:[{round:1,breaths:3,in:.6,out:.8},{round:2,breaths:2}]}
  }}};
}
test('legacy summaries, sessions without a band and incomplete sessions remain readable',()=>{
  const past=session(0),partial=session(1),off=session(2);
  partial.status='interrupted';delete off.result.timing.heart;
  const list=[partial,off,past],date=r=>r.id;
  const v=reports.view(list,0,date,memory());
  assert.equal(v.total,3);assert.equal(v.paused,true);assert.equal(v.sets.length,2);
  assert.deepEqual(v.sets[0].range,{min:56,max:103});assert.deepEqual(v.points,[]);
  assert.deepEqual(v.trends,[{index:2,time:'r0',min:56,max:103,hold:null}]);
  assert.equal(reports.view(list,1,date).sets[0].breath.in,.6);
  assert.equal(reports.view([],0,date).total,0);
});
test('retains the latest 20 plots independently of summaries and exposes the latest 12 completed trends',()=>{
  const store=memory(),list=[];store.setItem('stillfield-taps','kept');
  for(let i=0;i<24;i++){
    const r=session(i);list.unshift(r);
    assert(reports.save(r.id,[[2,70+i,1,1,0],[4,75+i,1,3,1]],store));
  }
  assert.equal(store.length,21);assert.equal(store.getItem('stillfield-taps'),'kept');
  const date=r=>r.id,latest=reports.view(list,0,date,store);
  assert.equal(latest.points[0][1],93);assert.equal(latest.total,24);
  assert.equal(latest.trends.length,12);assert.equal(latest.trends[0].time,'r12');
  assert.equal(reports.view(list,23,date,store).points.length,0);
  assert.equal(reports.save('bad',[[0,42,1,-1,1]],store),false);
  assert.equal(reports.save('bad',Array(1801).fill([0,72,1,1,0]),store),false);
  assert.equal(reports.save('r0',[[1,70,1,0,0]],{setItem(){throw Error('disabled');}}),false);
  assert.equal(reports.view(list,23,date,store).sets[0].range.max,103);
});
test('gaps over 2.5 seconds break both the plotted line and all duration measures',()=>{
  const p=Pulse.create(0);
  for(const ms of [5000,6000,8800,9800]){p.frame(ms,1,'return',true);p.sample(ms,89);}
  assert.deepEqual(p.trace().map(r=>[r[0],r[4]]),[[5,0],[6,0],[8.8,1],[9.8,0]]);
  const s=p.summary().sets[0];
  for(const a of [s.finalHold,s.return,s.range])assert.equal(a.seconds,2);
  assert.equal(p.summary().bands,null);
});
test('decimating long alternating traces preserves both ends, dropout boundaries and phase changes',()=>{
  const p=Pulse.create(0);
  for(let i=0;i<5400;i++){
    const t=i*1000;p.frame(t,i<3000?1:2,i===1600?'return':'breathing',i===1600);
    if(i===1722)continue;
    p.sample(t,i===1721?0:i%2?70:80);
  }
  const pts=p.trace();assert(pts.length<=1600);
  assert.equal(pts[0][0],0);assert.equal(pts.at(-1)[0],5399);
  assert(pts.some(p=>p[0]===1600&&p[3]===3));
  assert(pts.some(p=>p[0]===1723&&p[4]===1));
});

test('comparison aligns different sets to the returning inhale without interpolating gaps or incomplete sets',()=>{
  const r=session(3),store=memory(),sets=r.result.timing.breath.sets;
  Object.assign(sets[0],{completed:true,recoveryAt:22,releasedAt:36});
  Object.assign(sets[1],{completed:true,recoveryAt:81,releasedAt:98,estimated:true});
  sets.push({round:3,breaths:4,recoveryAt:110,completed:false});
  const read=()=>reports.view([r],0,x=>x.id,store).comparison;
  const trace=[[1,110,1,0,0],[20,70,1,1,0],[22,76,1,2,0],[28,86,1,3,1],[36,68,1,4,0],[61,51,1,5,0],
    [79,66,2,1,0],[81,72,2,2,0],[85,78,2,3,0],[98,63,2,4,0],[110,105,3,2,0]];
  reports.save(r.id,trace.slice(0,7),store);assert.equal(read(),null);
  reports.save(r.id,trace,store);const v=read();
  assert.equal(v.rows.length,2);assert.equal(v.min,63);assert.equal(v.max,86);
  assert.deepEqual(v.rows.map(row=>row.release),[14,17]);
  assert.deepEqual(v.rows[0].points,[[-2,70,0],[0,76,0],[6,86,1],[14,68,0]]);
  assert.deepEqual(v.rows[1].points,[[-2,66,0],[0,72,0],[4,78,0],[17,63,0]]);
});

test('phase plot v2 preserves release and rest, and old plots remain readable',()=>{
  const store=memory(),key='stillfield-heart-plot-v1.r1',r=session(1);
  const pts=Array.from({length:6},(_,i)=>[i,60+i,1,i,0]);
  const read=()=>reports.view([r],0,x=>x.id,store).points;
  assert(reports.save(r.id,pts,store));assert.deepEqual(read(),pts);
  assert(!reports.save(r.id,[[7,67,1,6,0]],store));assert.deepEqual(read(),pts);
  store.setItem(key,JSON.stringify({version:1,trace:pts}));assert.deepEqual(read(),[]);
  store.setItem(key,JSON.stringify({version:1,trace:pts.slice(0,4)}));assert.deepEqual(read(),pts.slice(0,4));
});
