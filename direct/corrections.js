(function(root){
  'use strict';
  // A tap is a timing hint. Only a separate, confirmed microphone segment
  // can contribute a training example. No audio or live trace goes to disk.
  const day=86400000, ttl=30*day, limit=14;
  const direction=d=>d==='in'||d==='out';
  const route=o=>'stillfield-taps-v1-'+(o.headphones?'phones':'speakers')+(o.reverseDirections?'-flip':'');
  const validTime=t=>Number.isFinite(t)&&t<=Date.now()&&Date.now()-t<ttl;
  const vector=v=>Array.isArray(v)&&v.length===9&&v.every(x=>Number.isFinite(x)&&Math.abs(x)<=100);
  const check=()=>root.StillfieldCheck;
  const median=values=>{
    const a=values.slice().sort((x,y)=>x-y),n=a.length;
    return (a[(n-1)>>1]+a[n>>1])/2;
  };

  function load(o){
    const blank={rows:[],approved:null};
    try{
      const data=JSON.parse(root.localStorage.getItem(route(o)));
      if(!Array.isArray(data?.rows)||data.rows.length>2*limit)return blank;
      blank.rows=data.rows.filter(r=>r&&direction(r.d)&&validTime(r.t)&&vector(r.v));
      const a=data.approved;
      if(validTime(a?.oldest)&&Array.isArray(a.pairs)&&a.pairs.length>=4&&a.pairs.length<=limit&&
         a.pairs.every(p=>Array.isArray(p)&&p.length===2&&p.every(vector)))blank.approved=a;
    }catch{}
    return blank;
  }
  function fit(approved){
    return approved?check().fitMouthPairs(approved.pairs):null;
  }
  function read(o){
    if(!o.mouth||o.hear==='single'||!o.direct)return null;
    return fit(load(o).approved);
  }
  function reset(onlyRoute){
    let ok=true;
    for(const headphones of onlyRoute?[onlyRoute.headphones]:[false,true]){
      for(const reverseDirections of [false,true]){
        try{root.localStorage.removeItem(route({headphones,reverseDirections}));}catch{ok=false;}
      }
    }
    return ok;
  }

  // Reserve two recent examples of EACH direction. Every training example
  // must be older than every test example, including for one-sided tap runs.
  function candidate(rows,previous,flipped){
    const groups=['in','out'].map(d=>rows.filter(r=>r.d===d));
    if(groups.some(g=>g.length<6))return null;
    const tests=groups.map(g=>g.slice(-2));
    const cut=Math.min(...tests.map(g=>rows.indexOf(g[0])));
    const training=['in','out'].map(d=>rows.slice(0,cut).filter(r=>r.d===d));
    const n=Math.min(...training.map(g=>g.length));
    if(n<4)return null;
    const pairs=Array.from({length:n},(_,i)=>training.map(g=>g[g.length-n+i].v));
    const proposed=check().fitMouthPairs(pairs);
    if(!proposed)return null;
    function passes(model,reverse){
      return model&&tests.every((g,i)=>g.every(r=>
        check().classify(model,r.v)===(i?-1:1)*(reverse?-1:1)));
    }
    if(!passes(proposed,false)||passes(previous,flipped))return null;
    return {pairs,oldest:Math.min(...training.flatMap(g=>g.slice(-n).map(r=>r.t)))};
  }
  function store(o,d,v){
    if(!vector(v))return 'Tempo only';
    const data=load(o);
    data.rows.push({t:Date.now(),d,v});
    if(data.rows.filter(r=>r.d===d).length>limit)
      data.rows.splice(data.rows.findIndex(r=>r.d===d),1);
    const approved=fit(data.approved);
    const prior=approved||check().read(o);
    const next=candidate(data.rows,prior,!approved&&o.reverseDirections);
    if(next)data.approved=next;
    try{root.localStorage.setItem(route(o),JSON.stringify(data));}
    catch{return 'Tempo only';}
    return next?'Next session':'Example saved';
  }

  // Compare spectral shape only. Loudness changes with effort and mic fit.
  // These short-lived examples can orient the display for a different wearer
  // without changing counting, gap timing or the saved calibration.
  function distance(a,b){
    let sum=0;
    for(let i=0;i<9;i++)if(i!==2)sum+=Math.min(144,(a[i]-b[i])**2);
    return Math.sqrt(sum/8);
  }
  function create(o,capture={}){
    let current=null,pending=null,feedback=null,early=[];
    const ref={in:null,out:null};
    let separation=0;
    const paired=()=>separation>=5;
    function vote(v){
      const a=distance(ref.in,v),b=distance(ref.out,v);
      if(Math.min(a,b)>Math.min(5,separation*.45)||Math.abs(a-b)<separation*.40)return null;
      return a<b?'in':'out';
    }
    function evidence(s,b){
      if(!s||!b.active||s.d||s.blocked)return {};
      const rows=s.rows;
      if(paired()){
        if(s.checked!==rows.length){
          const votes=rows.slice(-6).map(vote);
          s.match=votes.filter(v=>v==='in').length>=5?'in':votes.filter(v=>v==='out').length>=5?'out':null;
          s.checked=rows.length;
        }
        return {match:s.match};
      }
      if(!capture.profile?.mouth)return {};
      if(s.checked!==rows.length){
        const votes=rows.slice(-5).map(v=>check().classify(capture.profile,v)*(capture.reverseDirections?-1:1));
        s.agrees=votes.filter(v=>v===1).length>=4?'in':votes.filter(v=>v===-1).length>=4?'out':null;
        s.checked=rows.length;
      }
      return {profileAgrees:!!s.agrees&&s.agrees===b.direction};
    }
    let lastTap=-Infinity,lastFrame=-Infinity,allowed=false,moving=false,blocked=false;
    function clear(){
      current=pending=feedback=null;early=[];allowed=moving=blocked=false;
      lastTap=lastFrame=-Infinity;
    }
    function note(d,t,text){feedback={d,until:t+.72,text};}
    function label(s,d,t){
      // A disputed sound is still correctable on screen. It is not a
      // second observation and cannot vote in both directions.
      if(s.d&&s.d!==d)s.blocked=true;
      s.d=d;s.tap=t;
    }
    function correct(d,t){
      if(!direction(d)||!Number.isFinite(t)||!allowed||t<lastFrame||t-lastFrame>.25||t-lastTap<.32)return false;
      lastTap=t;
      if(current&&moving){
        // A release can arrive just before a rapid acoustic turn is confirmed.
        // Keep the old label until there is sound on the new side of that turn.
        current.before={d:current.d,tap:current.tap,blocked:current.blocked};
        label(current,d,t);
        note(d,t,'Aligned');
      }else{
        pending={d,t};
        note(d,t,d==='in'?'Next inhale':'Next exhale');
      }
      return true;
    }
    function finish(s,t){
      if(!s?.d)return;
      const clean=o.mouth&&!s.blocked&&s.rows.length>=6&&s.last-s.first>=.18&&
        s.last-s.tap>=.10&&s.last-s.start<=8;
      if(!clean){if(!pending)note(s.d,t,'Tempo only');return;}
      const v=s.rows[0].map((_,i)=>+median(s.rows.map(row=>row[i])).toFixed(2));
      if(vector(v)&&s.rows.filter(row=>distance(row,v)<=5).length>=s.rows.length*.7){
        ref[s.d]=v;
        separation=ref.in&&ref.out?distance(ref.in,ref.out):0;
      }
      const saved=store(o,s.d,v);
      if(!pending)note(s.d,t,saved);
    }
    function observe(t,r,h,phase,afterSpeech,guarded){
      if(!Number.isFinite(t)||t<lastFrame||t-lastFrame>.32)clear();
      lastFrame=t;
      blocked=phase==='recover'||r.interference||afterSpeech||guarded;
      if(blocked){
        current=pending=feedback=null;early=[];allowed=moving=false;
        return null;
      }
      if(pending&&t-pending.t>.85){note(pending.d,t,'Tempo only');pending=null;}
      if(h.ended){
        if(!pending&&current?.before&&current.last-current.tap<.08&&t-current.tap<.38){
          pending={d:current.d,t:current.tap};
          Object.assign(current,current.before);
        }
        finish(current,t);
        current=null;
      }
      // Retain only a quarter-second of normalized bands in memory. Fast
      // breaths may spend most of their duration awaiting confirmation.
      if(!current&&r.wide===true&&r.level>=r.on&&r.on>0&&r.low!=null&&r.high!=null&&r.shape?.length===6){
        if(!early.length||t-early.at(-1).t>=.03){
          const v=[20*Math.log10(Math.max(1e-8,r.low)/r.level),20*Math.log10(Math.max(1e-8,r.high)/r.level),0,...r.shape];
          if(vector(v))early.push({t,v});
        }
        early=early.filter(x=>t-x.t<=.26);
      }
      if(h.confirmed&&h.active){
        current={start:t-h.duration,rows:[],first:null,last:-Infinity,blocked:false};
        for(const x of early)if(x.t>=current.start){
          current.rows.push(x.v);
          if(current.first==null)current.first=x.t;
          current.last=x.t;
        }
        early=[];
        if(pending){label(current,pending.d,pending.t);note(pending.d,t,'Aligned');pending=null;}
      }
      moving=!!(current&&h.active&&h.sinceEnd===0&&r.level>0);
      if(!current||!h.active)return null;
      if(moving&&r.wide===true&&r.level>=r.on&&r.on>0&&r.low!=null&&r.high!=null&&
         r.shape?.length===6&&t-current.last>=.03&&current.rows.length<240){
        const v=[20*Math.log10(Math.max(1e-8,r.low)/r.level),20*Math.log10(Math.max(1e-8,r.high)/r.level),0,...r.shape];
        if(vector(v)){
          if(current.first==null)current.first=t;
          current.last=t;current.rows.push(v);
        }
      }
      return current.d||null;
    }
    function view(t,b,guarded){
      allowed=!blocked&&!guarded&&!b.interference&&!b.returning&&b.roundPhase!=='recover'&&
        b.phase!=='unavailable'&&!b.cue&&(!b.ever||b.active||b.quietSeconds<5);
      if(!allowed){
        current=pending=feedback=null;early=[];
        return {canCorrect:false};
      }
      const flash=feedback&&feedback.until>t?feedback:null;
      return {canCorrect:true,corrected:flash?.d||'',tapNote:flash?.text||'',
        paired:paired(),...evidence(current,b),direction:b.active&&current?.d||null};
    }
    return {correct,observe,view,clear};
  }
  const api={create,reset,read};
  root.StillfieldTaps=api;
  if(typeof module==='object'&&module.exports)module.exports=api;
})(typeof window==='undefined'?globalThis:window);
