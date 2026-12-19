(function(root){
  'use strict';
  const unit=x=>Math.max(0,Math.min(x,1));
  const short=x=>+x.toFixed(5);
  const number=d=>d==='in'?1:d==='out'?-1:0;
  const label=n=>n===1?'In':n===-1?'Out':n===0?'Still':'Lost';
  const Check=root.StillfieldCheck;
  const reportKey='stillfield-last-fit-v1';
  function scope(enabled){
    if(!enabled||root.location.origin!=='http://127.0.0.1:28417')return null;
    const id=crypto.randomUUID();
    let buffer=[],since=-5,last=-1,connected=false,closed=false,chain=Promise.resolve(),pending=0;
    function send(state,report){
      if(closed)return;
      const end=state==='done'||state==='cancel';
      if(end)closed=true;
      if(pending>=2&&!end){buffer=[];return;}
      const body=JSON.stringify({id,state,rows:buffer,report});
      buffer=[];pending++;
      chain=chain.then(async()=>{
        const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),1450);
        try{
          const reply=await fetch('http://127.0.0.1:28419/sample',{method:'POST',
            headers:{'Content-Type':'application/json'},body,mode:'cors',credentials:'omit',
            redirect:'error',referrerPolicy:'no-referrer',signal:controller.signal});
          connected=reply.ok&&(await reply.json()).ok===true;
        }catch{connected=false;}finally{clearTimeout(timer);pending--;}
      });
    }
    function sample(t,state,input,b,r,pos){
      if(closed||t-last<.049)return;
      last=t;
      buffer.push([short(t),short(input.level),short(input.on),number(b.direction),short(unit(b.fill)),r,
        pos==null?null:short(unit(pos))]);
      if(t-since>=1){since=t;send(state);}
    }
    return {sample,send,connected:()=>connected};
  }
  function create(options){
    const stream=scope(options.share);
    const mouthOnly=!!(options.direct&&options.mouth);
    let begun=null,topReady=false,ended=false,profile=null,challenger=null,report=null;
    let lastAt=-1,lastTotal=0,lastBase=0,lastT=null,lapse=false,missing=0;
    let pendingRise=false,pendingBase=false,pendingMic=false,badReference=false;
    const train=[],test=[];
    const detected=b=>b.interference?'speech':!b.active?'quiet':
      b.directionKnown===true&&number(b.direction)?b.direction:'unclear';
    const direction=b=>number(options.direct?detected(b):b.direction);
    function sample(t,input,b,base,stage,route,expected){
      if(!options.usbCheck||!options.direct)return;
      const on=input.on*(profile?.scale||options.profile?.scale||1);
      const db=input.level>0?20*Math.log10(input.level/on):-60;
      b.checkSample={elapsed:short(t),stage,route,expected,detected:detected(b),
        baseline:detected(base),strength:short(Math.max(-60,Math.min(60,db)))};
    }
    const other=options.side==='right'?'Left':'Right';
    function interrupt(){
      if(begun!==null||(!options.side&&lastAt>=0))lapse=true;
    }
    function cancel(){
      if(!ended)stream?.send('cancel');
      ended=true;
    }
    function finish(){
      report=options.side?Check.assess(train,test,profile):
        options.direct?Check.directScore(test,profile,mouthOnly):Check.guidedScore(test,profile);
      if(lapse||badReference||missing>2){
        report.accept=report.enough=report.usable=false;
      }
      report.interrupted=lapse||badReference||missing>2;
      report.saved=Check.save(options,profile,report);
      if(report.detail){
        if(report.interrupted)report.detail.reason='Check interrupted';
        else if(report.accept&&!report.saved)report.detail.reason='Could not save this tuning';
      }
      report.usb=!!stream?.connected();
      report.headphones=options.headphones;
      report.sound=options.sound;
      report.right=options.side==='right';
      report.scale=profile?.scale??null;
      try{root.localStorage.setItem(reportKey,JSON.stringify(report));}catch{}
      ended=true;stream?.send('done',report);
    }
    // The prompts are a reference schedule only. They are never supplied
    // as phase labels to either microphone engine.
    function guided(t,input,base){
      const secs=t-3,turn=Math.max(0,Math.floor(secs/15)),mouth=mouthOnly||turn%2===1;
      const part=Math.max(0,secs)%5,cycle=Math.floor(secs/5),inhale=part<2.2;
      if(secs<0){
        sample(t,input,base,base,'prepare',mouth?'mouth':'nose','');
        stream?.sample(t,'setup',input,base,null,null);
        base.checkLines=[mouth?'Mouth breathing only':'Start with your nose','Follow only if comfortable · '+Math.ceil(-secs)];
        return base;
      }
      if(options.direct&&secs>=60){
        if(lastAt<0||t-lastAt>.32)lapse=true;
        if(!ended)finish();
        base.checkLines=['Check complete',''];
        return base;
      }
      if(secs>=30&&!challenger){
        profile=mouthOnly?Check.mouthFit(train):Check.guidedFit(train);
        if(profile){
          challenger=root.createLiveBreath({hear:'both',profile,direct:!!options.direct,mouth:mouthOnly});
          challenger.start();lastTotal=0;
        }else {challenger=true;lastTotal=lastBase;}
        pendingRise=pendingBase=pendingMic=false;
      }
      const b=profile?challenger.update(t,input,null):base;
      const checking=secs>=30;
      const inner=inhale?part>.38&&part<1.78:part>2.58&&part<4.48;
      pendingBase||=base.total>lastBase;pendingMic||=b.total>lastTotal;
      lastBase=base.total;lastTotal=b.total;
      if(t-lastAt>=.044){
        if(lastAt>=0&&t-lastAt>.32||options.direct&&lastAt<0&&secs>.32)lapse=true;
        lastAt=t;
        const row={cycle,t:secs,type:inner?(mouth?2:0)+(inhale?0:1):-1,m:direction(b),mRise:pendingMic,audible:b.active&&!b.interference,
          base:direction(base),baseRise:pendingBase};
        const speech=options.direct&&input.interference;
        if(speech&&inner)missing+=.05;
        row.input={level:speech?0:input.level,on:input.on,low:input.low,high:input.high,shape:input.shape};
        (checking?test:train).push(row);
        pendingBase=pendingMic=false;
      }
      stream?.sample(t,checking?'test':'fit',{...input,on:input.on*(profile?.scale||options.profile?.scale||1)},b,null,null);
      const n=mouthOnly?6:3;
      const change=!mouthOnly&&part>3.1&&cycle%3===2&&cycle<11;
      const note=change?'Next · '+(mouth?'Nose':'Mouth'):(checking?'Checking':'Learning')+'   '+(cycle%n+1)+' / '+n;
      const activity=options.direct?(b.interference?'Speech':b.active?'Heard':'Quiet'):
        (b.active?label(number(b.direction)):'Quiet');
      b.checkLines=[(mouth?'Mouth':'Nose')+'    ·    '+(inhale?'Easy inhale':'Easy exhale'),
        note+'   ·   Mic '+activity+(stream?(stream.connected()?' · USB live':' · USB offline'):'')];
      sample(t,input,b,base,checking?'check':'learn',mouth?'mouth':'nose',inhale?'in':'out');
      if(secs>=60&&!ended)finish();
      return b;
    }
    function step(t,input,rib,engine) {
      // The reference never enters either mic engine. Each one's threshold,
      // display fill, events and timing use exactly the normal production path.
      const good=input&&Number.isFinite(input.on)&&input.on>0;
      const base=engine.update(t,good?input:null,null);
      if(!good){interrupt();return base;}
      if(!options.side)return guided(t,input,base);
      const position=rib?.available&&Number.isFinite(rib.fixedRatio)?rib.fixedRatio:null;
      const dir=position==null?null:rib.phase==='expanding'?1:rib.phase==='releasing'?-1:0;
      const link=stream?(stream.connected()?' · USB live':' · USB offline'):'';
      if(begun===null) {
        let prompt=other+' trigger or pinch after an easy '+(rib?.stage||'exhale');
        let note='Rest the '+options.side+' hand on your ribs';
        if(!rib?.available)prompt='Waiting for '+options.side+' hand or controller';
        else if(rib.depth!=null){
          if(position!=null&&position>.6)topReady=true;
          prompt='Let your breath out comfortably';
          note='The check starts automatically';
          if(topReady&&position!=null&&position<.27){
            begun=t;engine.start();lastBase=lastTotal=base.total;
          }
        }
        stream?.sample(t,'setup',input,base,dir,position);
        base.checkLines=[prompt,note+link];
        return base;
      }
      const elapsed=t-begun;
      if(lastT!==null&&t-lastT>.3)lapse=true;
      if(position==null)missing+=Math.max(0,t-(lastT??t));
      if(position!=null&&(position<-.42||position>2.6))badReference=true;
      lastT=t;
      // Freeze after 30 seconds. A short warm-up lets a new detector settle
      // before scoring starts. It sees no reference values during evaluation.
      if(elapsed>=30&&profile===null&&!challenger){
        profile=Check.fit(train);
        challenger=profile?root.createLiveBreath({hear:'both',profile}):engine;
        if(challenger!==engine){challenger.start();lastTotal=0;}
      }
      const b=challenger&&challenger!==engine?challenger.update(t,input,null):base;
      const scoring=elapsed>=33;
      pendingRise||=!!rib?.onset&&position!=null;
      pendingBase||=base.total>lastBase;pendingMic||=b.total>lastTotal;
      lastBase=base.total;lastTotal=b.total;
      if(t-lastAt>=.044){
        lastAt=t;
        const row={t:elapsed,r:dir,pos:position,rise:pendingRise,m:number(b.direction),mRise:pendingMic,
          base:number(base.direction),baseRise:pendingBase,fill:b.fill};
        if(elapsed<30)train.push({...row,input:{level:input.level,on:input.on,low:input.low,high:input.high}});
        else if(scoring)test.push(row);
        pendingRise=pendingBase=pendingMic=false;
      }
      stream?.sample(t,scoring?'test':'fit',{...input,on:input.on*(profile?.scale||options.profile?.scale||1)},b,dir,position);
      const left=Math.max(0,Math.ceil(73-elapsed));
      const cue=dir===null?'Rib tracking lost':!scoring?'Learning · Breathe naturally':'Checking · Keep your own pace';
      b.checkLines=[cue+'   '+left+' s',
        'Mic '+(b.active?label(number(b.direction)):'Quiet')+'    ·    Ribs '+label(dir)+link];
      if(elapsed>=73&&!ended)finish();
      return b;
    }
    return {step,cancel,interrupt,report:()=>report,readyForMusic:()=>!!challenger};
  }
  function showReport(report){
    const $=id=>document.getElementById(id);
    if(!report)try{report=JSON.parse(root.localStorage.getItem(reportKey));}catch{}
    const box=$('fitResults');box.replaceChildren();box.hidden=!report;
    if(!report)return;
    const p=x=>Number.isFinite(x)?Math.round(100*x)+'%':'untested';
    const line=(name,value)=>{
      const row=document.createElement('div'),label=document.createElement('span'),valueEl=document.createElement('b');
      label.textContent=name;valueEl.textContent=value;row.append(label,valueEl);box.append(row);
    };
    const title=document.createElement('strong');
    title.textContent=report.saved?'Personal tuning saved':!report.enough?'Too little reliable signal to tune':
      report.accept?'Could not save this tuning':report.usable?'Current settings kept':'Mic agreement too low to tune';
    box.append(title);
    line('Last check', (report.headphones?'Headphones':'Speakers')+(report.sound?'':' · sound off'));
    if(report.guided){
      line('Mic count',report.micCount+' for 6 cued cycles');
      line('Nose · in / out',p(report.noseIn)+' / '+p(report.noseOut));
      line('Mouth · in / out',p(report.mouthIn)+' / '+p(report.mouthOut));
      line('Sound alone · no sequence',p(report.acoustic));
      if(report.candidate)line('Previous · in / out',p(report.priorInhale)+' / '+p(report.priorExhale));
      const note=document.createElement('p');
      note.textContent='Agreement with later prompts assumes you followed them. Mic sound alone cannot verify depth or a hold.';
      box.append(note);return;
    }
    line('Motion coverage',p(report.coverage));
    if(report.enough){
      line('Breaths',report.micCount+' mic · '+report.ribCount+' ribs');
      line('Matched starts',report.matches+' of '+report.ribCount+(report.onsetError==null?'':' · '+report.onsetError.toFixed(2)+' s median error'));
      line('Inhale / exhale agreement',p(report.inhale)+' / '+p(report.exhale));
      if(report.candidate)line('Previous mic settings',p(report.priorInhale)+' / '+p(report.priorExhale));
      line('Depth ordering',report.depthAgreement==null?'Too little variation':p(report.depthAgreement)+' · '+report.depthPairs+' comparisons');
      const n=report.top+report.bottom;
      line('Still intervals',n?report.top+' high · '+report.bottom+' low':'No clear examples');
      if(n)line('Quiet overlap',report.pauseMatches+' of '+n+(report.pauseError==null?'':' · '+report.pauseError.toFixed(2)+' s median error'));
      if(report.extraQuiet)line('Other quiet intervals',String(report.extraQuiet));
    }
    const note=document.createElement('p');
    note.textContent=report.enough?
      'These estimates compare mic and rib motion on later breaths. Neither signal proves lung volume or a hold.':
      'Keep the controller resting lightly on your lower ribs. You can try again with comfortable breaths.';
    box.append(note);
  }
  root.StillfieldCheckSession={create,showReport};
})(typeof window==='undefined'?globalThis:window);
