(function(root){
  'use strict';
  // Traces are a disposable, bounded cache. Never evict an older session
  // summary, a calibration or the user's tap examples to make room.
  const key='stillfield-heart-plot-v1.',limit=20;
  // The storage namespace remains stable. Version 2 extends the four
  // legacy trace kinds with the release (4) and between-set rest (5).
  const valid=(p,v)=>Array.isArray(p)&&p.length===5&&Number.isFinite(p[0])&&p[0]>=0&&
    Number.isInteger(p[1])&&p[1]>0&&p[1]<=240&&Number.isInteger(p[2])&&p[2]>0&&
    Number.isInteger(p[3])&&p[3]>=0&&p[3]<=(v===2?5:3)&&(p[4]===0||p[4]===1);
  function save(id,trace,storage){
    if(!id||!Array.isArray(trace)||!trace.length||trace.length>1800||!trace.every(p=>valid(p,2)))return false;
    try{
      const s=storage||root.localStorage, name=key+id, old=[];
      const data=JSON.stringify({when:Date.now(),version:2,trace});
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
      const file=JSON.parse((storage||root.localStorage).getItem(key+id)),points=file?.trace;
      if(Array.isArray(points)&&points.length<=1800&&points.every(p=>valid(p,file.version)))return points;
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
      const range=h.range||rangeOf([h.breathing,h.serene,h.return,h.release,h.rest]);
      sets.set(h.round,{...row,...h,range});
    }
    return [...sets.values()].sort((a,b)=>a.round-b.round);
  }
  // Overlay in seconds relative to the detected return. Preserve the original
  // point times and break flags. A pulse gap is never filled or resampled.
  function comparison(sets,points){
    const anchors=new Map();
    for(const s of sets){
      const b=s.breath;
      if(!b?.completed || !Number.isFinite(b.recoveryAt) || !Number.isFinite(b.releasedAt) ||
          b.recoveryAt<0 || b.releasedAt<=b.recoveryAt)continue;
      anchors.set(s.round,{round:s.round,zero:b.recoveryAt,release:b.releasedAt-b.recoveryAt,points:[]});
    }
    for(const [t,bpm,round,,gap] of points){
      const row=anchors.get(round);
      if(!row)continue;
      const dt=t-row.zero;
      if(dt>=-10 && dt<=row.release+5)row.points.push([Math.round(dt*100)/100,bpm,gap]);
    }
    const rows=[...anchors.values()].filter(r=>r.points.length>=2 &&
      r.points.some(p=>p[0]>=0 && p[0]<=r.release));
    if(rows.length<2)return null;
    const values=rows.flatMap(r=>r.points.map(p=>p[1]));
    return {rows,min:Math.min(...values),max:Math.max(...values),
      end:5*Math.ceil(Math.max(...rows.map(r=>r.release+5))/5)};
  }
  function view(history,index,date,storage){
    const list=history.filter(r=>r.options?.mode==='breathe'&&r.result?.timing&&
      (r.result.timing.heart?.sets?.length||r.result.timing.breath?.soundsMatched));
    const at=Math.max(0,Math.min(list.length-1,Number.isInteger(index)?index:0));
    const trends=[];
    for(const [i,r] of list.entries()){
      if(r.status!=='complete')continue;
      const sets=r.result.timing.heart?.sets||[];
      const range=rangeOf(sets.flatMap(s=>[s.breathing,s.serene,s.return,s.release,s.rest]));
      if(!range)continue;
      const hold=rangeOf(sets.map(s=>s.finalHold));
      trends.push({index:i,time:date(r),...range,hold:hold?.max??null});
      if(trends.length===12)break;
    }
    const current=list[at];
    if(!current)return {total:0,index:0,sets:[],trends:[],points:[]};
    const t=current.result.timing;
    const points=read(current.id,storage),sets=setsOf(t);
    return {index:at,total:list.length,time:date(current),paused:current.status==='interrupted',
      sets,comparison:comparison(sets,points),baseline:t.heart?.baseline??null,bands:t.heart?.bands??null,
      points,seconds:Math.max(current.result.elapsed||0,points.at(-1)?.[0]||0),
      trends:trends.reverse()};
  }
  const api={save,read,view};
  root.StillfieldReports=api;
  if(typeof module==='object'&&module.exports)module.exports=api;
})(typeof window==='undefined'?globalThis:window);
