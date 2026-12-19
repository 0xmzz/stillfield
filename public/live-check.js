(function(root){
  'use strict';
  // Both entry and an explicit in-session retry use the same filter settings.
  root.openStillfieldMic=(prefs,signal)=>root.StillfieldBreathInput.open({
    live:true,headphones:prefs.headphones,signal,direct:!!prefs.direct,mouth:!!prefs.mouth,
    spectrum:!!prefs.mouth||!!prefs.calibrating||prefs.profile?.feature==='dual',
    attackFloor:prefs.direct?.00023:.00035,attackRatio:prefs.direct?1.48:1.55,releaseRatio:1.22,permissionTimeoutMs:30000
  });
  function createLiveCheck(launch,getSound) {
    const $=id=>document.getElementById(id);
    const play=$('resetPlay'),check=$('livePreflight'),source=$('liveSource'),phones=$('livePhones');
    let ready=false,mic=null,engine=null,pending=null,poll=null,timeout=null,locked=true,xr=false,checking=true;
    let signal=null,calibration=null,profile=null;
    const fit=$('fitSetup'),guide=$('fitGuide').textContent;
    const music=$('musicSetup'), tunes=root.StillfieldHomecoming;
    let score='homecoming',mixCode='',verse=true;
    try {
      const saved=JSON.parse(localStorage.getItem('stillfield-sound-v1'));
      if(saved?.score==='classic')score='classic';
      if(tunes.decode(saved?.mixCode))mixCode=saved.mixCode;
      verse=saved?.verse!==false;
    }catch{}
    $('musicOpen').hidden=false;
    $('musicOpen').onclick=()=>{
      $('scoreOld').checked=score==='classic';$('scoreNew').checked=score!=='classic';
      $('verseOn').checked=verse;$('mixCode').value=mixCode;
      $('mixImport').open=false;
      $('mixStatus').textContent=mixCode?'Sound Studio mix '+mixCode+(score==='classic'?' · inactive':''):'';
      music.showModal();music.scrollTop=0;
    };
    $('musicClose').onclick=()=>music.close();
    // Audition the actual live instruments without opening a microphone,
    // starting XR or creating a practice record. Never change the mute setting.
    const preview=$('musicPreview');
    let demo=null;
    function stopDemo(){
      if(!demo)return;
      const {ctx,player,timer}=demo;demo=null;
      clearInterval(timer);player?.stop();
      setTimeout(()=>ctx.close().catch(()=>{}),ctx.state==='running'?720:0);
      preview.setAttribute('aria-pressed','false');
      preview.textContent='Preview both passages';
    }
    preview.onclick=async()=>{
      if(demo){stopDemo();return;}
      let ctx;
      try{
        ctx=new (root.AudioContext||root.webkitAudioContext)();
        const run=demo={ctx};
        const player=run.player=root.createLiveBreathAudio(ctx,{
          score:$('scoreOld').checked?'classic':'homecoming',headphones:phones.checked,
          mixCode:$('mixCode').value.trim(),volume:.38
        });
        preview.setAttribute('aria-pressed','true');preview.textContent='Stop preview';
        await ctx.resume();
        if(demo!==run)return;
        const start=ctx.currentTime;
        function tick(){
          const t=ctx.currentTime-start,returning=t>=7;
          if(!music.open||t>=14){stopDemo();return;}
          const title=returning?'Stop · Return':'Stop · Still water';
          if(preview.textContent!==title)preview.textContent=title;
          player.update({elapsed:t,breath:{phase:returning?'return':'quiet',active:false,
            returning,pause:returning?'return':'release',settled:Math.min(1,t*1.6),
            song:root.stillfieldLakeSong(t,returning)}});
        }
        run.timer=setInterval(tick,32);tick();
      }catch{
        if(ctx&&demo?.ctx!==ctx)return;
        stopDemo();$('mixStatus').textContent='Audio preview unavailable. Check headset sound.';
      }
    };
    music.addEventListener('close',stopDemo);
    $('musicForm').addEventListener('change',stopDemo);
    document.addEventListener('visibilitychange',()=>{if(document.hidden)stopDemo();});
    window.addEventListener('pagehide',stopDemo);
    $('mixClear').onclick=()=>{$('mixCode').value='';$('mixStatus').textContent='';};
    $('mixCode').oninput=()=>{$('scoreNew').checked=true;$('mixStatus').textContent='';};
    $('musicForm').onsubmit=e=>{
      e.preventDefault();
      const value=$('mixCode').value.trim();
      if(value&&!tunes.decode(value)){
        $('mixImport').open=true;$('mixStatus').textContent='Check the five digits from Sound Studio.';return;
      }
      score=$('scoreOld').checked?'classic':'homecoming';
      verse=$('verseOn').checked;mixCode=value;
      let note=score==='classic'?'Release and Return':mixCode?'Homecoming · '+mixCode:'Homecoming';
      try{localStorage.setItem('stillfield-sound-v1',JSON.stringify({score,verse,mixCode}));}
      catch{note+=' · this visit only';}
      music.close();refresh();
      $('resetStatus').textContent=note+(getSound()?'':' · Sound is off');
    };
    const prompt=message=>{$('liveSignal').textContent=message;};
    const meter=x=>{$('liveMeter').style.transform='scaleX('+x+')';};
    const side=()=>['left','right'].includes(source.value)?source.value:null;
    const options=()=>({live:true,nightfall:true,mode:'breathe',hands:false,duration:0,binaural:phones.checked&&$('liveBeat').checked,
      headphones:phones.checked,side:calibration?calibration.side:side(),hear:!calibration&&source.value==='single'?'single':'both',
      calibrating:!!calibration,share:!!calibration?.share,profile,sound:getSound(),score,verse,mixCode:score==='classic'?'':mixCode});
    try {
      const prev=localStorage.getItem('stillfield-live-source');
      if(['both','single','left','right'].includes(prev))source.value=prev;
    } catch {}
    function refresh(isLocked=locked,supported=xr,searching=checking){
      locked=isLocked;xr=supported;checking=searching;
      const active=!!(pending||mic);
      if(!checking && !xr && side())source.value='both';
      for(const option of source.options) if(['left','right'].includes(option.value))option.disabled=!xr;
      play.disabled=!!(locked||checking||pending||mic&&!ready);
      source.disabled=phones.disabled=$('liveBeat').disabled=locked||checking||!!calibration;
      $('fitOpen').hidden=!xr;
      $('fitOpen').disabled=locked||checking||active;
      $('musicOpen').disabled=locked||checking||active;
      $('liveBeatRow').hidden=!phones.checked;
      check.toggleAttribute('open',active);
      $('liveCancel').hidden=!active;
      $('resetStartText').textContent=pending?'Checking mic…':ready?calibration?'Start calibration':xr?'Start in headset':'Start session':mic?'Listening…':'Check microphone';
      $('practiceTitle').textContent=calibration?'Calibrate':'Breathe';
      $('practiceIntro').textContent=calibration?calibration.side?
        'Rest the '+calibration.side+' hand on your ribs. Tap with the other hand when prompted.':
        'Start with your nose. Follow the cues only if comfortable. No controller needed.':side()?
        'Rest the '+side()+' hand or controller on your lower ribs. You’ll mark two positions in VR with your other hand.':
        source.value==='single'?'Best if only one part of each breath is audible. Light follows the sound. Direction stays unlabeled.':
        root.StillfieldCheck.read(options())?'Personal mic tuning is active. The sphere follows your breath and the dotted ring tracks sound.':
        'Start with three easy breaths, beginning with an inhale. The sphere fills with each breath. The dotted ring tracks sound.';
    }
    function clear(){
      clearTimeout(timeout);clearInterval(poll);
      pending?.abort();pending=null;mic?.close();mic=null;engine=null;ready=false;
      calibration=null;profile=null;signal=null;meter(0);prompt('Microphone off');refresh();
    }
    function fail(message){clear();prompt(message);}
    function preflight(){
      if(locked||pending||mic)return;
      const controller=pending=new AbortController();
      profile=root.StillfieldCheck.read(options());
      const prefs=options();
      $('resetStatus').textContent='';
      prompt('Allow the mic. Checking room sound…');refresh();
      root.openStillfieldMic(prefs,controller.signal).then(handle=>{
        if(controller!==pending){handle.close();return;}
        pending=null;mic=handle;
        if(mic.status()!=='ready'){
          fail(mic.status()==='noisy'?'Too much room noise. Try a quieter spot.':'Mic unavailable. Check your browser’s mic permission and retry.');
          return;
        }
        engine=root.createLiveBreath(prefs);
        const began=performance.now();
        prompt('Listening locally. Take an easy breath.');refresh();
        poll=setInterval(()=>{
          const now=performance.now();
          if(!mic)return;
          const frame=mic.frame(now);
          if(!frame||mic.status()!=='ready'){fail('Mic signal lost. Check permission and try again.');return;}
          const result=engine.update(now/1000,frame,null);
          signal={level:result.level,fill:result.level,phase:'flow'};
          meter(result.level);
          if(!ready && (result.prepared||calibration&&now-began>2400&&frame.level>0)){
            ready=true;prompt(result.prepared?(getSound()?'Sound detected · Ready to sync':'Ready · Music is off'):'Weak signal · Calibration available');refresh();
          } else if(!ready && now-began>6500)prompt('No clear breath yet. Check the mic or room noise.');
        },25);
        timeout=setTimeout(()=>fail('Mic paused. Check again when you’re ready.'),90000);
      }).catch(()=>{if(controller===pending)fail('Could not start the mic. Check permission and retry.');});
    }
    function take(){
      if(!ready||mic?.status()!=='ready'){clear();throw Error('Check the microphone again.');}
      const input={mic,engine};
      mic=engine=null;clear();return input;
    }
    function click(){if(ready)launch(xr?'xr':'flat');else preflight();}
    function open(report){
      clear();
      $('fitSide').value='';$('fitGuide').textContent=guide;
      $('fitShare').checked=false;
      $('fitLink').hidden=location.origin!=='http://127.0.0.1:28417';
      $('fitForget').hidden=!root.StillfieldCheck.read({...options(),hear:'both'});
      root.StillfieldCheckSession.showReport(report);
      fit.showModal();fit.scrollTop=0;
    }
    $('fitOpen').onclick=()=>open();
    $('fitClose').onclick=()=>fit.close();
    $('fitSide').onchange=()=>{
      $('fitGuide').textContent=$('fitSide').value?
        'Rest a hand or controller on your lower ribs. Tap with the other hand twice during setup, then breathe comfortably for 73 seconds. No holds needed.':guide;
    };
    $('fitForget').onclick=()=>{
      root.StillfieldCheck.reset(options());$('fitForget').hidden=true;
      $('fitResults').textContent='Personal tuning cleared for this audio setup.';$('fitResults').hidden=false;
      refresh();
    };
    $('fitBegin').onclick=()=>{
      if(!xr||locked)return;
      calibration={side:$('fitSide').value||null,share:!$('fitLink').hidden&&$('fitShare').checked};
      fit.close();preflight();
    };
    $('liveCancel').onclick=clear;
    phones.onchange=source.onchange=()=>{
      try{localStorage.setItem('stillfield-live-source',source.value);}catch{}
      clear();
    };
    document.addEventListener('visibilitychange',()=>{if(document.hidden&&(pending||mic))clear();});
    window.addEventListener('pagehide',clear);
    return {options,click,refresh,clear,take,open,signal:()=>signal};
  }
  root.createLiveCheck=createLiveCheck;
})(window);
