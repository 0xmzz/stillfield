(function(root){
  'use strict';
  // Traces are a disposable, bounded cache. Never evict an older session
  // summary, a calibration or the user's tap examples to make room.
  const key='stillfield-heart-plot-v1.',limit=20;
  const valid=p=>Array.isArray(p)&&p.length===5&&Number.isFinite(p[0])&&p[0]>=0&&
    Number.isInteger(p[1])&&p[1]>0&&p[1]<=240&&Number.isInteger(p[2])&&p[2]>0&&
    [0,1,2,3].includes(p[3])&&(p[4]===0||p[4]===1);
  function save(id,trace,storage){
    if(!id||!Array.isArray(trace)||!trace.length||trace.length>1800||!trace.every(valid))return false;
    try{
      const s=storage||root.localStorage, name=key+id, old=[];
      const data=JSON.stringify({when:Date.now(),trace});
      if(data.length>60000)return false;
      for(let i=0;i<s.length;i++){
        const k=s.key(i);if(!k?.startsWith(key)||k===name)continue;
        // A short prefix is enough for the timestamp, even on a full trace.
        const first=s.getItem(k)?.slice(0,40);
        old.push([k,Number(first?.match(/"when":(\d+)/)?.[1])||0]);
      }
      old.sort((a,b)=>a[1]-b[1]);
      while(old.length>=limit)s.removeItem(old.shift()[0]);
      try{s.setItem(name,data);}
      catch(e){
        if(e?.name!=='QuotaExceededError'||!old.length)return false;
        s.removeItem(old[0][0]);s.setItem(name,data);
      }
      return true;
    }catch{return false;}
  }
  function read(id,storage){
    try{
      const points=JSON.parse((storage||root.localStorage).getItem(key+id))?.trace;
      if(Array.isArray(points)&&points.length<=1800&&points.every(valid))return points;
    }catch{}
    return [];
  }
  function rangeOf(phases){
    const valid=phases.filter(x=>x?.min>0&&x.max>=x.min);
    return valid.length?{min:Math.min(...valid.map(x=>x.min)),max:Math.max(...valid.map(x=>x.max))}:null;
  }
  function setsOf(timing){
    const sets=new Map();
    for(const s of timing.breath?.sets||[]){
      if(s.breaths>0||s.quiet!=null||s.returnQuiet!=null)
        sets.set(s.round,{round:s.round,breath:s});
    }
    for(const h of timing.heart?.sets||[]){
      const row=sets.get(h.round)||{round:h.round};
      const range=h.range||rangeOf([h.breathing,h.serene,h.return]);
      sets.set(h.round,{...row,...h,range});
    }
    return [...sets.values()].sort((a,b)=>a.round-b.round);
  }
  function view(history,index,date,storage){
    const list=history.filter(r=>r.options?.mode==='breathe'&&r.result?.timing&&
      (r.result.timing.heart?.sets?.length||r.result.timing.breath?.soundsMatched));
    const at=Math.max(0,Math.min(list.length-1,Number.isInteger(index)?index:0));
    const trends=[];
    for(const [i,r] of list.entries()){
      if(r.status!=='complete')continue;
      const sets=r.result.timing.heart?.sets||[];
      const range=rangeOf(sets.flatMap(s=>[s.breathing,s.serene,s.return]));
      if(!range)continue;
      const hold=rangeOf(sets.map(s=>s.finalHold));
      trends.push({index:i,time:date(r),...range,hold:hold?.max??null});
      if(trends.length===12)break;
    }
    const current=list[at];
    if(!current)return {total:0,index:0,sets:[],trends:[],points:[]};
    const t=current.result.timing;
    const points=read(current.id,storage);
    return {index:at,total:list.length,time:date(current),paused:current.status==='interrupted',
      sets:setsOf(t),baseline:t.heart?.baseline??null,bands:t.heart?.bands??null,
      points,seconds:Math.max(current.result.elapsed||0,points.at(-1)?.[0]||0),
      trends:trends.reverse()};
  }
  const api={save,read,view};
  root.StillfieldReports=api;
  if(typeof module==='object'&&module.exports)module.exports=api;
})(typeof window==='undefined'?globalThis:window);
