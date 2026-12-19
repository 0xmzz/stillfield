(function(root,factory){
  'use strict';
  const api=factory();
  if(typeof module==='object'&&module.exports)module.exports=api;
  if(root)root.StillfieldPace=api;
})(typeof globalThis!=='undefined'?globalThis:this,function(){
  'use strict';
  const dir=d=>d==='in'||d==='out';
  const unit=n=>Number.isFinite(n)?Math.min(1,Math.max(0,n)):0;

  // A readout of the current sound. No opening countdown, alternating clock
  // or phase prediction. The detector alone owns the count and quiet timers.
  function create(){
    let last=null,shown=null,source=null,conflict=false,previous=false,fill=.38;
    let pending=null,since=0,frames=0,accepted=null;
    function reset(){
      shown=source=pending=accepted=null;
      conflict=previous=false;
      frames=0;
    }
    function update(t,b,taps){
      const dt=last==null?0:Math.min(.2,Math.max(0,t-last));
      if(last!=null&&(t<last||t-last>.32))reset();
      last=t;
      const hidden=!b||!b.active||b.preview||b.single||b.interference||
        b.phase==='unavailable'||b.digitalQuiet||b.cue||b.returning||b.roundPhase==='recover';
      if(hidden){
        reset();
        fill=b?.single||b?.returning||b?.preview?unit(b.fill):.38;
        return {direction:'unknown',evidence:'none',fill,pace:null};
      }
      if(b.onset||!previous)reset();
      previous=true;
      const manual=taps?.direction;
      // A paired example from this session takes precedence for the display
      // only. A plain hiss or rumble can be either direction on a Quest mic.
      const calibrated=b.personal&&b.directionKnown&&dir(b.direction)&&taps?.profileAgrees!==false;
      const predicted=taps?.paired?taps.match:calibrated?b.direction:null;
      if(dir(manual)){
        shown=manual;source='manual';conflict=false;
      }else if(source!=='manual'&&!conflict){
        if(!dir(predicted)){
          pending=null;frames=0;
          // If the evidence goes away, do not keep displaying the old word.
          shown=null;source=null;
        }else if(pending!==predicted){
          if(accepted&&accepted!==predicted)conflict=true;
          shown=null;source=null;pending=predicted;since=t;frames=1;
        }else if(++frames>=3&&t-since>=.07){
          accepted=shown=predicted;source=taps?.paired?'pair':'profile';
        }
      }
      // A running meter follows measured signal strength, without a moving
      // deadline. It stays responsive even with no directional evidence.
      const level=unit(b.level);
      const target=shown&&source!=='pair'?unit(b.fill):
        shown==='in'?.38+.59*level:shown==='out'?.38-.34*level:.38+.20*level;
      fill+=(target-fill)*(1-Math.exp(-dt/.09));
      return {direction:shown||'unknown',evidence:source||'signal',fill,
        pace:{direction:shown||'unknown',progress:level,opacity:1}};
    }
    return {update};
  }
  return {create};
});
