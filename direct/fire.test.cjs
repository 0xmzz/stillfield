'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const {create} = require('./fire.js');

const clocks = new WeakMap();
function drive(fire, seconds, reading, b = {}, display = {}) {
  let out;
  const steps = Math.max(1, Math.ceil(seconds * 100));
  let t=clocks.get(fire)||0;
  for (let i = 0; i < steps; i++) out = fire.update(t+=.01, b, display, reading);
  clocks.set(fire,t);
  return out;
}
const ready = (level, extra = {}) => ({status:'ready', level, on:.003, off:.0018, ...extra});

test('campfire starts neutral and every output is bounded', () => {
  const fire = create();
  assert.deepEqual(fire.update(0, {}, {}, ready(0)), {fireWind:0,fireHeat:0,fireCatch:0,fireGrowth:0,fireBed:0,fireQuiet:0,fireReturn:0,fireDraw:0,fireSoft:0,fireRustle:0,fireFade:0,fireBeat:0});
  fire.toggle(true);
  const out = fire.update(.1, {}, {}, ready(0));
  for (const value of Object.values(out)) assert(value >= 0 && value <= 1);
});

test('tiny click is rejected, but a soft sustained puff drives wind quickly', () => {
  const fire = create(); fire.toggle(true);
  const click = drive(fire, .04, ready(.06));
  assert.equal(click.fireWind, 0);
  drive(fire, .2, ready(.0004));
  const accepted = {active:true, ever:true, level:.6, direction:'out', directionKnown:true};
  const puff = drive(fire, .12, ready(.0028), accepted, {direction:'out', directionKnown:true});
  assert(puff.fireWind > .15 && puff.fireHeat > 0);
  const ended = drive(fire, .03, ready(.0018));
  assert(ended.fireWind < puff.fireWind * .7);
  const warm = drive(fire, .6, ready(.0018), {ever:true}, {direction:'out', directionKnown:true});
  assert(warm.fireCatch > .2);
  assert(drive(fire, 2.5, ready(.0018), {ever:true}, {direction:'out', directionKnown:true}).fireCatch < warm.fireCatch);
});

test('strong confirmed outward airflow adds heat without rewarding a long hold', () => {
  const fire = create(); fire.toggle(true);
  const b = {active:true, ever:true, level:.9, direction:'out', directionKnown:true, strokeOnset:true, round:1};
  const gust = drive(fire, .25, ready(.012), b, {direction:'out', directionKnown:true});
  assert(gust.fireWind > .65 && gust.fireHeat > 0);
  const held = drive(fire, 8, ready(.0018), {...b, strokeOnset:false, active:false}, {direction:'out', directionKnown:true});
  assert(held.fireWind < .02 && held.fireHeat < .5);
});

test('hard blowing quenches first, delays relight, and ignores rapid gaps', () => {
  const fire = create(); fire.toggle(true);
  const b = {active:true, ever:true, level:1, direction:'out', directionKnown:true};
  const first = drive(fire, .55, ready(.041, {on:.00024, off:.00008}), b, {direction:'out', directionKnown:true});
  assert(first.fireWind>.7 && first.fireHeat>0);
  const gap = drive(fire, .22, ready(.00008, {on:.00024, off:.00008}), {ever:true}, {direction:'out', directionKnown:true});
  assert(gap.fireCatch<.05);
  const second = drive(fire, .28, ready(.041, {on:.00024, off:.00008}), b, {direction:'out', directionKnown:true});
  assert(second.fireCatch<.05);
  const early = drive(fire, .3, ready(.00008, {on:.00024, off:.00008}), {ever:true}, {direction:'out', directionKnown:true});
  assert(early.fireCatch<.16);
  const later = drive(fire, .85, ready(.00008, {on:.00024, off:.00008}), {ever:true}, {direction:'out', directionKnown:true});
  assert(later.fireCatch>early.fireCatch && later.fireCatch>.12);
});

test('unconfirmed strong sound never stores heat, bed fuel, or relight', () => {
  const fire=create();fire.toggle(true);
  const pending={active:true,ever:false,level:1,direction:'out',directionKnown:true};
  const pendingGust=drive(fire,.8,ready(.041,{on:.00024,off:.00008}),pending,{direction:'out',directionKnown:true});
  assert(pendingGust.fireWind<.27);
  const quiet=drive(fire,1.2,ready(.00008,{on:.00024,off:.00008}),{ever:false},{direction:'out',directionKnown:true});
  assert.equal(quiet.fireHeat,0); assert.equal(quiet.fireBed,0); assert.equal(quiet.fireCatch,0);
});

test('known inhales, returning inhales, speech and mic loss do not blow the fire', () => {
  const fire = create(); fire.toggle(true);
  const inhale = drive(fire, .4, ready(.012), {active:true, level:.8, direction:'in', directionKnown:true}, {direction:'in', directionKnown:true});
  assert.equal(inhale.fireWind, 0);
  const returning = drive(fire, .4, ready(.012), {active:true, level:.8, returning:true}, {});
  assert.equal(returning.fireWind, 0);
  const speech = drive(fire, .4, ready(.012, {interference:true}), {active:true, level:.8}, {});
  assert.equal(speech.fireWind, 0);
  const missing = drive(fire, .4, {status:'unavailable'}, {active:true, level:.8}, {});
  assert.equal(missing.fireWind, 0);
});

test('known inhale gathers the flame without applying an outward gust', () => {
  const fire = create(); fire.toggle(true);
  const b = {active:true, ever:true, level:.8, direction:'in', directionKnown:true};
  const inhale = drive(fire, .5, ready(.012), b, {direction:'in', directionKnown:true});
  assert.equal(inhale.fireWind, 0);
  assert(inhale.fireDraw>.2 && inhale.fireDraw<=1);
  const quiet = drive(fire, .8, ready(.0018), {ever:true, active:false}, {direction:'unknown', directionKnown:false});
  assert(quiet.fireDraw<inhale.fireDraw);
});

test('a current outward sound wins over a stale inhale label, but never a manual choice',()=>{
  const b={active:true,ever:true,level:.8,direction:'out',directionKnown:true};
  const f=create();f.toggle(true);
  const old={direction:'in',directionKnown:true,evidence:'profile'};
  const gust=drive(f,.35,ready(.012),b,old);
  assert(gust.fireWind>.58);assert.equal(gust.fireDraw,0);
  const corrected=drive(f,.55,ready(.012),b,{...old,evidence:'manual'});
  assert(corrected.fireWind<.01 && corrected.fireDraw>.3);
});
test('quiet embers respond to a sustained recent drop, never an old baseline or a single dip',()=>{
  function run(list,quiet=true) {
    const f=create(); f.toggle(true);
    let sample,ms=0;
    for(const bpm of list){
      const heart={bpm,delta:-28,at:ms,phase:'serene',count:12};
      for(let j=0;j<60;j++){
        ms+=1000/60;
        sample=f.update(ms/1000,{ever:true,active:!quiet,quietSeconds:quiet?8:0,serene:quiet},{},
          ready(.0004,{now:ms,heart}));
      }
    }
    const before=sample.fireSoft;
    for(let i=0;i<600;i++){
      ms+=1000/60;
      sample=f.update(ms/1000,{ever:true,quietSeconds:9,serene:true},{},ready(.0004,{now:ms}));
    }
    return {before,after:sample.fireSoft};
  }
  const drop=[87,87,86,86,83,80,74,72,72,71];
  const soft=run(drop);assert(soft.before>.27 && soft.before<.85 && soft.after<soft.before*.1);
  assert.equal(run([70,70,70,70,70,54,70,70]).before,0);
  assert.equal(run(drop,false).before,0);
});

test('the round number cannot light unheated wood', () => {
  const fire = create(); fire.toggle(true);
  assert.equal(drive(fire, .05, ready(0), {round:1}).fireGrowth, 0);
  assert.equal(drive(fire, .05, ready(0), {round:2}).fireGrowth, 0);
  assert.equal(drive(fire, .05, ready(0), {round:4}).fireGrowth, 0);
  assert.equal(drive(fire, .05, ready(0), {round:2}).fireGrowth, 0);
});

test('a released gust latches its catch envelope at a 60Hz frame rate', () => {
  const fire = create(); fire.toggle(true);
  let t = 0, out;
  const puff = ready(.010), b = {active:true, ever:true, level:.6};
  for (let i = 0; i < 18; i++) { t += 1 / 60; out = fire.update(t, b, {}, puff); }
  const off = ready(.0018);
  let peak = 0;
  for (let i = 0; i < 72; i++) { t += 1 / 60; out = fire.update(t, {active:false, ever:true, level:0}, {}, off); if(i<18)assert.equal(out.fireCatch,0); peak = Math.max(peak, out.fireCatch); }
  assert(peak > .2);
});

test('clean quiet dims the lake, return settles without a deadline, kindling persists',()=>{
  const fire=create();fire.toggle(true);
  const puff={active:true,ever:true,level:.78,round:1};
  const start=drive(fire,.08,ready(.01),puff);
  assert(start.fireWind>.15 && start.fireBed<.03);
  const warmer=drive(fire,3,ready(.01),puff);
  const quiet={ever:true,active:false,quietSeconds:12};
  const dim=drive(fire,9,ready(.0004),quiet);
  assert(dim.fireQuiet>.99 && dim.fireHeat<warmer.fireHeat && dim.fireBed===warmer.fireBed);
  const back=drive(fire,4,ready(.0004),{...quiet,returning:true});
  assert(back.fireReturn>.9 && back.fireWind<.01);
  const later=drive(fire,32,ready(.0004),{...quiet,returning:true});
  assert(later.fireReturn>.99 && later.fireGrowth===warmer.fireGrowth && later.fireBed===warmer.fireBed);
  const next=drive(fire,5,ready(.01),{...puff,round:2});
  assert(next.fireReturn<.02 && next.fireQuiet<.02 && next.fireGrowth>later.fireGrowth && next.fireBed>later.fireBed);
});

test('lost input, digital zeros and speech never ignite or dim the scene',()=>{
  const fire=create();fire.toggle(true);
  drive(fire,.22,ready(.013));
  for(const reading of [null,{status:'ended'},ready(0,{digitalQuiet:true}),ready(.02,{interference:true})]){
    const r=drive(fire,2,reading,{ever:true,quietSeconds:8});
    assert.equal(r.fireCatch+r.fireHeat+r.fireQuiet+r.fireBed,0);
  }
});

test('loud mouth sounds stay distinct even with a very low ambient noise floor',()=>{
  const f=create();f.toggle(true);
  const air={ever:true,active:true,level:1,strokeStrength:1,directionKnown:false};
  const mic=level=>ready(level,{on:.00024,off:.00008});
  const hard=drive(f,.41,mic(.041),air);
  const medium=drive(f,.32,mic(.014),air);
  const soft=drive(f,.32,mic(.005),air);
  assert(hard.fireWind>.63 && hard.fireWind>medium.fireWind+.14);
  assert(medium.fireWind>soft.fireWind+.12);
  const off=drive(f,.34,mic(.000085),air);
  assert(off.fireWind<.01);
  const inSound=drive(f,.42,mic(.022),{...air,direction:'in',directionKnown:true});
  assert(inSound.fireDraw>.48 && inSound.fireWind<.01);
});
test('a pending sound has a small initial response and speech cuts that response quickly',()=>{
  const f=create();f.toggle(true);
  const mic=ready(.044,{on:.00024,off:.00008});
  const pending=drive(f,.17,mic,{active:false});
  assert(pending.fireWind>.1 && pending.fireWind<.27);
  const blocked=drive(f,.1,{...mic,interference:true},{active:false});
  assert(blocked.fireWind<.01 && blocked.fireCatch===0);
});

test('soft, medium and hard uncertain puffs produce a monotonic early rustle',()=>{
  const sample=level=>{
    const f=create();f.toggle(true);
    const b={active:true,ever:true,level:0,direction:'unknown',directionKnown:false};
    let out;
    for(let i=0;i<8;i++) out=f.update(i*.01,b,{},ready(level));
    return out.fireRustle;
  };
  const soft=sample(.0045),medium=sample(.014),hard=sample(.041);
  assert(soft>0 && soft<medium && medium<hard);
  assert(hard<=1);
});

test('voice-guarded speech rustles briefly without wind, heat or catch',()=>{
  const f=create();f.toggle(true);
  const b={active:false,ever:true,quietSeconds:0,roundPhase:'breathe'};
  const speech=ready(0,{interference:true,rustle:.92});
  f.update(.01,b,{},speech);
  const first=f.update(.11,b,{},speech);
  const later=f.update(.3,b,{},ready(0));
  assert(first.fireRustle>0);
  assert(later.fireRustle<first.fireRustle);
  assert.equal(first.fireWind,0);
  assert.equal(first.fireHeat,0);
  assert.equal(first.fireCatch,0);
});

test('rustle stops during hold, Return, digital quiet and lost input',()=>{
  const f=create();f.toggle(true);
  const speech=ready(0,{interference:true,rustle:.9});
  for(const b of [
    {active:true,ever:true,roundPhase:'hold'},
    {active:true,ever:true,returning:true,phase:'return'},
    {active:true,ever:true,digitalQuiet:true},
    {active:true,ever:true,phase:'unavailable'}
  ]){
    const out=f.update(.01,b,{},speech);
    assert.equal(out.fireRustle,0);
  }
});

test('explicit Campfire pauses have different ember states and no synthetic heartbeat',()=>{
  const fire=create();fire.toggle(true);
  const quiet={ever:true,active:false,quietSeconds:12,round:1,campStage:'serene'};
  const serene=drive(fire,1.2,ready(.0004),quiet);
  const returnIn=drive(fire,.45,ready(.0004),{...quiet,campStage:'return',returning:true});
  const hold=drive(fire,1.5,ready(.0004),{...quiet,campStage:'hold'});
  assert.equal(serene.fireReturn,0);
  assert(returnIn.fireReturn>.2 && returnIn.fireReturn<.9);
  assert(hold.fireReturn>.4 && hold.fireReturn<.9);
  assert(hold.fireQuiet>serene.fireQuiet*.8);
  assert.equal(hold.fireBeat,0);
});

test('release exhale settles gently and leaves the suspended coal state behind',()=>{
  const fire=create();fire.toggle(true);
  const hold={ever:true,active:false,quietSeconds:16,round:1,campStage:'hold'};
  drive(fire,.8,ready(.0004),hold);
  const release={ever:true,active:true,strokeOnset:true,level:.9,direction:'out',directionKnown:true,
    round:1,campStage:'release'};
  const out=drive(fire,.55,ready(.012),release,{direction:'out',directionKnown:true});
  assert(out.fireWind>.02 && out.fireWind<.4);
  assert(out.fireCatch<.35);
  const rest=drive(fire,.75,ready(.0004),{ever:true,active:false,round:1,campStage:'rest'});
  assert(rest.fireWind<.02 && rest.fireReturn<.4 && rest.fireQuiet>.1);
});

test('full hold ignores audible input and never turns heart rate into a beat',()=>{
  const fire=create();fire.toggle(true);
  const b={ever:true,active:true,strokeOnset:true,level:1,direction:'out',directionKnown:true,
    round:1,campStage:'hold'};
  const out=drive(fire,1,ready(.041,{now:1000,heart:{bpm:140,at:1000}}),b,{direction:'out',directionKnown:true});
  assert.equal(out.fireWind,0);
  assert.equal(out.fireDraw,0);
  assert.equal(out.fireBeat,0);
});
