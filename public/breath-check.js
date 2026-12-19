(function(root){
  'use strict';
  const unit=x=>Math.max(0,Math.min(x,1));
  const rounded=x=>Number.isFinite(x)?+x.toFixed(3):null;
  const median=values=>{
    if(!values.length)return null;
    const a=values.slice().sort((x,y)=>x-y),k=Math.floor(a.length/2);
    return a.length%2?a[k]:(a[k-1]+a[k])/2;
  };
  const features=['tilt','hiss','loud'];
  function group(rows,key) {
    const groups=[];
    let active;
    for(const row of rows){
      const label=key(row);
      if(!label){active=null;continue;}
      if(!active || active.label!==label || row.t-active.end>.18){
        active={start:row.t,end:row.t,label,rows:[]};groups.push(active);
      }
      active.end=row.t;active.rows.push(row);
    }
    return groups;
  }
  // Estimate the sound of one phase using one vote per stretch of
  // sustained independent rib movement. No microphone labels enter the fit.
  function fit(rows){
    const voices={1:[],'-1':[]},noise=[];
    for(const row of rows)if(row.r===0&&row.input)noise.push(row.input.level/row.input.on);
    for(const part of group(rows,row=>row.r)){
      if(part.end-part.start<.32)continue;
      const sound=part.rows.map(row=>row.input).filter(s=>s&&s.level>0&&s.on>0);
      if(sound.length<5)continue;
      const ratios=sound.map(f=>f.level/f.on);
      const volume=median(ratios);
      const voiced=sound.filter(f=>f.level/f.on>=volume*.7);
      const band=key=>median(voiced.map(f=>20*Math.log10(Math.max(1e-8,f[key])/f.level)).filter(Number.isFinite));
      voices[part.label].push({volume,tilt:band('low'),hiss:band('high'),loud:20*Math.log10(volume)});
    }
    if(Math.min(voices[1].length,voices[-1].length)<3)return null;
    const soft=Math.min(...[1,-1].map(key=>median(voices[key].map(v=>v.volume))));
    const room=median(noise);
    if(soft<.8||(room!=null&&soft<room*1.35))return null;
    const scale=+Math.max(.7,Math.min(1.45,soft*.66,Math.max(1,(room||0)*1.8))).toFixed(2);
    let best=null,quality=0;
    for(const feature of features){
      const sorted=[1,-1].map(key=>voices[key].map(v=>v[feature]).filter(Number.isFinite));
      if(sorted.some(a=>a.length<3))continue;
      const centers=sorted.map(median);
      const gap=Math.abs(centers[0]-centers[1]);
      const variation=sorted.map((a,i)=>median(a.map(x=>Math.abs(x-centers[i]))));
      const separation=gap/(.8+variation[0]+variation[1]);
      if(gap<2.2||separation<1.6||separation<=quality)continue;
      const correction=feature==='loud'?20*Math.log10(scale):0;
      quality=separation;
      best={feature,low:Math.min(...centers)-correction,high:Math.max(...centers)-correction,
        inhaleLow:centers[0]<centers[1],scale};
    }
    return best;
  }
  function agreement(rows,field){
    const byPhase=side=>rows.filter(r=>r.r===side);
    const directional=[1,-1].map(side=>{
      const moving=byPhase(side);
      return moving.length?moving.filter(r=>r[field]===side).length/moving.length:null;
    });
    const good=rows.filter(r=>r.r!==null);
    const starts=good.filter(r=>r.rise).map(r=>r.t);
    const sounds=rows.filter(r=>r[field+'Rise']).map(r=>r.t);
    const errors=[],remaining=sounds.slice();
    for(const onset of starts){
      const offset=remaining.findIndex(t=>Math.abs(t-onset)<=.95);
      if(offset!==-1)errors.push(Math.abs(onset-remaining.splice(offset,1)[0]));
    }
    return {ins:rounded(directional[0]),outs:rounded(directional[1]),actual:starts.length,
      predicted:sounds.length,matched:errors.length,delay:rounded(median(errors))};
  }
  function pauseStats(rows) {
    // At an extreme of the fixed rib reference a sustained, unmoving
    // controller is only evidence of a plateau. Score overlaps one-to-one.
    const still=group(rows,x=>x.r===0?(x.pos>=.68?1:x.pos<=.32?-1:0):0);
    const silent=group(rows,x=>x.r!==null&&x.m===0?1:0);
    const complete=a=>a.end-a.start>=1.45&&a.start>rows[0].t+.15&&a.end<rows.at(-1).t-.15;
    const pauses=still.filter(complete),quiet=silent.filter(complete),delta=[];
    let top=0,bottom=0;
    for(const a of pauses){
      if(a.label===1)top++;else bottom++;
      const i=quiet.findIndex(b=>Math.min(a.end,b.end)-Math.max(a.start,b.start)>=.55*Math.max(a.end-a.start,b.end-b.start));
      if(i<0)continue;
      const b=quiet.splice(i,1)[0];
      delta.push(Math.abs(a.end-a.start-b.end+b.start));
    }
    return {top,bottom,pauseMatches:delta.length,pauseError:rounded(median(delta)),extraQuiet:quiet.length};
  }
  function depthStats(rows){
    // Compare the actual display at each peak with how far the controller
    // moved over the same breath. Saturated fills are ties, not successes.
    const peaks=[];
    let cycle=[];
    for(const row of rows){
      if(row.r===null){cycle=[];continue;}
      if(row.rise){
        if(cycle.length&&cycle.some(x=>x.r===-1)){
          const positions=cycle.map(x=>x.pos),fills=cycle.map(x=>x.fill);
          peaks.push([Math.max(...positions)-Math.min(...positions),Math.max(...fills)-Math.min(...fills)]);
        }
        cycle=[];
      }
      if(row.rise||cycle.length)cycle.push(row);
    }
    let pairs=0,correct=0;
    for(let i=0;i<peaks.length;i++)for(let j=0;j<i;j++){
      const delta=peaks[i][0]-peaks[j][0];
      if(Math.abs(delta)<.18)continue;
      pairs++;
      if(Math.sign(delta)*(peaks[i][1]-peaks[j][1])>.035)correct++;
    }
    return {depthCycles:peaks.length,depthPairs:pairs,depthAgreement:pairs>=3&&peaks.length>=4?rounded(correct/pairs):null};
  }
  function assess(train,test,profile) {
    const coverage=rows=>rows.length?rows.filter(x=>x.r!==null).length/rows.length:0;
    const candidate=agreement(test,'m'),prior=agreement(test,'base');
    const enough=coverage(train)>=.92&&coverage(test)>=.92&&candidate.actual>=4&&
      [1,-1].every(s=>test.filter(x=>x.r===s).length>=40);
    const quality=result=>Math.min(result.ins??0,result.outs??0)*.5+
      result.matched/Math.max(1,result.predicted,result.actual)*.5;
    const usable=enough&&candidate.ins>=.65&&candidate.outs>=.65&&candidate.delay!=null&&candidate.delay<=.55&&
      candidate.matched>=.8*Math.max(candidate.actual,candidate.predicted);
    const gaps=pauseStats(test);
    const accept=!!profile&&usable&&quality(candidate)>=quality(prior)+.025&&gaps.extraQuiet===0&&
      candidate.ins>=prior.ins-.05&&candidate.outs>=prior.outs-.05;
    return {enough,accept,usable,candidate:!!profile,coverage:rounded(coverage(test)),fitCoverage:rounded(coverage(train)),
      ribCount:candidate.actual,micCount:candidate.predicted,matches:candidate.matched,onsetError:candidate.delay,
      inhale:candidate.ins,exhale:candidate.outs,priorInhale:prior.ins,priorExhale:prior.outs,priorCount:prior.predicted,
      ...gaps,...depthStats(test)};
  }
  // Four sound templates use only the centers of the prompted windows.
  // Validate these on later cues, without giving the classifier the cues.
  function guidedFit(rows){
    const blocks=[];
    for(let i=0;i<4;i++){
      const windows=rows.filter(x=>x.type===i&&x.input?.level>0&&x.input.on>0);
      if(windows.length<30)return null;
      const level=median(windows.map(x=>x.input.level/x.input.on));
      const clear=windows.filter(x=>x.input.level/x.input.on>Math.max(.69,.6*level));
      if(clear.length<24||new Set(clear.map(x=>x.cycle)).size<2||level<.78)return null;
      const v=[...['low','high'].map(k=>median(clear.map(x=>20*Math.log10(Math.max(1e-8,x.input[k])/x.input.level)).filter(Number.isFinite))),
        20*Math.log10(level)];
      if(clear.every(x=>x.input.shape?.length===6))
        for(let band=0;band<6;band++)v.push(median(clear.map(x=>x.input.shape[band])));
      if(!v.every(Number.isFinite))return null;
      blocks.push(v);
    }
    const scale=+Math.max(.7,Math.min(1.25,Math.min(...blocks.map(v=>10**(v[2]/20)))*.7)).toFixed(2);
    for(const v of blocks)v[2]-=20*Math.log10(scale);
    for(const i of [0,2])if(!blocks[i].some((x,k)=>Math.abs(x-blocks[i+1][k])>(k===2?3:2)))return null;
    return {feature:'dual',blocks,scale};
  }
  // Learn the contrast between this person's mouth sounds. Each early
  // stroke supplies one robust observation, regardless of length or gain.
  // The third coordinate is level above threshold. It never votes on direction.
  function mouthFit(rows){
    const sample=[];
    for(let cycle=0;cycle<6;cycle++){
      const pair=[];
      for(let type=2;type<4;type++){
        const items=rows.filter(x=>x.type===type&&x.cycle===cycle).map(r=>r.input)
          .filter(f=>f.level>=f.on&&f.on>0&&f.low!=null&&f.high!=null);
        if(items.length<8)break;
        const spectra=items.map(f=>[
          20*Math.log10(Math.max(1e-8,f.low)/f.level),20*Math.log10(Math.max(1e-8,f.high)/f.level),
          0,...(f.shape||[])]);
        const complete=spectra.filter(a=>a.length===9&&a.every(Number.isFinite));
        const values=complete.length>=8?complete:spectra.map(a=>a.slice(0,3));
        pair.push(values[0].map((_,k)=>median(values.map(v=>v[k]))));
      }
      if(pair.length===2)sample.push(pair);
    }
    return fitMouthPairs(sample);
  }
  // One independent observation of each direction per pair. The same
  // estimator is used for guided windows and explicitly labelled sounds.
  function fitMouthPairs(sample){
    if(sample.length<4)return null;
    const cols=sample.every(pair=>pair.every(v=>v.length===9))?9:3;
    function fit(pairs){
      const center=[0,1].map(d=>Array.from({length:cols},(_,i)=>median(pairs.map(p=>p[d][i]))));
      const [a,b]=center;
      // Regularized within-class scatter. Downweight inconsistent bands,
      // including low-frequency wind blasts and narrow mouth whistles.
      const spread=a.map((_,j)=>Math.max(j<2?3.5:2,1.4826*median(pairs.flatMap(pair=>
        pair.map((v,d)=>Math.abs(v[j]-center[d][j]))))));
      const contrast=a.map((x,j)=>j===2?0:Math.max(-3,Math.min(3,(x-b[j])/spread[j])));
      if(Math.hypot(...contrast)<1.25)return null;
      return {feature:'dual',mouth:true,scale:1,blocks:[a,b,a,b],spread,contrast};
    }
    // Reject a split driven by a single unusual sound before validation.
    let votes=[0,0];
    sample.forEach((pair,i)=>{
      const p=fit(sample.filter((_,k)=>i!==k));
      if(p)for(let d=0;d<2;d++)if(classify(p,pair[d])===(d?-1:1))votes[d]++;
    });
    return votes.every(n=>n>=Math.ceil(.66*sample.length))?fit(sample):null;
  }
  function mouthDirection(profile,vector){
    const [a,b]=profile.blocks;
    let margin=0,norm=0,distIn=0,distOut=0;
    for(let k=0;k<a.length;k++){
      if(k===2)continue;
      if(!Number.isFinite(vector[k]))return 0;
      const scale=profile.spread[k],w=profile.contrast[k];
      const da=(vector[k]-a[k])/scale,db=(vector[k]-b[k])/scale;
      margin+=w*Math.max(-4,Math.min(4,(da+db)/2));
      norm+=w*w;
      distIn+=Math.min(25,da*da);distOut+=Math.min(25,db*db);
    }
    if(norm<1||Math.min(distIn,distOut)>10*(a.length-1)||Math.abs(margin)<.24*Math.sqrt(norm))return 0;
    return margin>0?1:-1;
  }
  function classify(profile,vector){
    if(profile.mouth)return mouthDirection(profile,vector);
    const weights=[6,5,8,7,7,7,7,7,7];
    const d=profile.blocks.map(v=>Math.hypot(...v.map((value,k)=>(value-vector[k])/weights[k])));
    const a=Math.min(d[0],d[2]),b=Math.min(d[1],d[3]);
    if(!Number.isFinite(a+b)||Math.abs(a-b)<.17||Math.min(a,b)>4)return 0;
    return a<b?1:-1;
  }
  function guidedScore(test,profile){
    // Independent of the live counter's alternation rule. Blindly classify
    // acoustic windows, with no phase order, cue index or prior direction.
    let examined=0,correct=0;
    const perType=[0,0,0,0],matched=[0,0,0,0];
    if(profile)for(const part of group(test,x=>x.type>=0?x.type+1:0)){
      for(let i=0;i<part.rows.length;){
        const at=part.rows[i].t,frames=[];
        while(i<part.rows.length&&part.rows[i].t-at<.2)frames.push(part.rows[i++].input);
        if(frames.length<3)continue;
        const k=part.label-1;examined++;perType[k]++;
        const vectors=frames.filter(f=>f.level>=f.on*profile.scale).map(f=>[
          20*Math.log10(Math.max(1e-8,f.low)/f.level),20*Math.log10(Math.max(1e-8,f.high)/f.level),
          20*Math.log10(f.level/(f.on*profile.scale)),...(f.shape||[])]);
        if(vectors.length<2)continue;
        const prediction=classify(profile,vectors[0].map((_,j)=>median(vectors.map(v=>v[j]))));
        if(prediction===(k%2===0?1:-1)){correct++;matched[k]++;}
      }
    }
    const acoustic=examined?rounded(correct/examined):null;
    const reliable=acoustic>=.68&&perType.every((n,i)=>n>=6&&matched[i]/n>=.5);
    const results=[0,1,2,3].map(type=>{
      const part=test.filter(x=>x.type===type);
      const hits=key=>part.length?part.filter(x=>x[key]===(type%2===0?1:-1)).length/part.length:0;
      return {rate:hits('m'),prior:hits('base'),count:part.length,cycles:new Set(part.filter(x=>x.m!==0).map(x=>x.cycle)).size};
    });
    const avg=(i,key)=>(results[i][key]+results[i+2][key])/2;
    const enough=results.every(a=>a.count>=30&&a.cycles>=2);
    const micCount=test.filter(x=>x.mRise).length,priorCount=test.filter(x=>x.baseRise).length;
    const usable=enough&&results.every(a=>a.rate>=.55)&&Math.abs(micCount-6)<=1;
    const improved=results.every(a=>a.rate>=a.prior-.06)&&Math.abs(micCount-6)<=Math.abs(priorCount-6)&&
      (results.some(a=>a.rate>a.prior+.04)||Math.abs(micCount-6)<Math.abs(priorCount-6)||
      acoustic>=.84&&results.every(a=>a.rate>=a.prior-.01));
    return {guided:true,enough,usable,acoustic,accept:!!profile&&reliable&&usable&&improved,candidate:!!profile,micCount,priorCount,
      inhale:rounded(avg(0,'rate')),exhale:rounded(avg(1,'rate')),priorInhale:rounded(avg(0,'prior')),priorExhale:rounded(avg(1,'prior')),
      noseIn:rounded(results[0].rate),noseOut:rounded(results[1].rate),mouthIn:rounded(results[2].rate),mouthOut:rounded(results[3].rate)};
  }
  // A single vote for each of the 12 later cues. Unknowns stay in the
  // denominator, so one clear frame surrounded by silence can't win a cue.
  function directScore(test,profile,mouth=false){
    const detail={hits:[],opposite:[],prior:[],priorOpposite:[],acoustic:[],reason:''};
    let enough=true;
    function majority(rows,field){
      if(rows.length<10)return 0;
      for(const sign of [1,-1]){
        if(rows.filter(row=>row[field]===sign).length>rows.length/2)return sign;
      }
      return 0;
    }
    function acousticVote(rows){
      if(!profile||rows.length<10)return 0;
      const vectors=rows.map(x=>x.input).filter(f=>f.level>0&&f.on>0&&f.level>=f.on*profile.scale).map(f=>[
        20*Math.log10(Math.max(1e-8,f.low)/f.level),20*Math.log10(Math.max(1e-8,f.high)/f.level),
        20*Math.log10(f.level/(f.on*profile.scale)),...(f.shape||[])])
        .filter(v=>v.length===profile.blocks[0].length&&v.every(Number.isFinite));
      if(vectors.length<=rows.length/2)return 0;
      return classify(profile,vectors[0].map((_,j)=>median(vectors.map(v=>v[j]))));
    }
    for(let k=0;k<4;k++){
      if(mouth&&k<2){
        for(const field of ['hits','opposite','prior','priorOpposite','acoustic'])detail[field].push(0);
        continue;
      }
      const sign=k%2?-1:1,first=mouth||k<2?6:9;
      let hits=0,prior=0,opposite=0,priorOpposite=0,acoustic=0;
      for(let cycle=first;cycle<first+(mouth?6:3);cycle++){
        const rows=test.filter(x=>x.type===k&&x.cycle===cycle);
        if(rows.length<10)enough=false;
        const now=majority(rows,'m'),before=majority(rows,'base');
        if(now===sign)hits++;else if(now===-sign)opposite++;
        if(before===sign)prior++;else if(before===-sign)priorOpposite++;
        if(acousticVote(rows)===sign)acoustic++;
      }
      detail.hits.push(hits);detail.prior.push(prior);detail.opposite.push(opposite);
      detail.priorOpposite.push(priorOpposite);detail.acoustic.push(acoustic);
    }
    const sum=a=>a.reduce((x,y)=>x+y,0);
    const strong=a=>mouth?a[2]>=5&&a[3]>=5:a.every(n=>n>=2)&&sum(a)>=10;
    const micCount=test.filter(x=>x.mRise).length,priorCount=test.filter(x=>x.baseRise).length;
    const usable=enough&&strong(detail.hits)&&Math.abs(micCount-6)<=1;
    const improved=sum(detail.hits)>sum(detail.prior)&&detail.hits.every((n,i)=>n>=detail.prior[i])
      &&Math.abs(micCount-6)<=Math.abs(priorCount-6);
    const accept=!!profile&&usable&&strong(detail.acoustic)&&improved;
    detail.reason=!enough?'Incomplete cues':!profile?(mouth?'Mouth sounds overlapped':'Could not separate the four sounds'):
      !strong(detail.hits)?'Too few clear matches':!strong(detail.acoustic)?'Weak sound-only agreement':
      !usable?'The breath count was off':!improved?'No clear improvement over current tuning':'Better match on later cues';
    const avg=(a,i)=>rounded((a[i]+a[i+2])/6);
    const [noseIn,noseOut,mouthIn,mouthOut]=detail.hits.map((n,k)=>mouth&&k<2?null:rounded(n/(mouth?6:3)));
    if(mouth){
      const coverage=type=>{
        const rows=test.filter(x=>x.type===type);
        return rows.length?rounded(rows.filter(r=>r.audible).length/rows.length):null;
      };
      detail.inCoverage=coverage(2);detail.outCoverage=coverage(3);
    }
    return {guided:true,mouth,enough,usable,acoustic:profile?rounded(sum(detail.acoustic)/12):null,accept,
      candidate:!!profile,micCount,priorCount,inhale:avg(detail.hits,0),exhale:avg(detail.hits,1),
      priorInhale:avg(detail.prior,0),priorExhale:avg(detail.prior,1),noseIn,noseOut,mouthIn,mouthOut,detail};
  }
  function profileKey(o){
    if(o.direct&&o.mouth)return 'stillfield-mic-fit-v5-mouth-'+(o.headphones?'headphones':'speakers');
    if(o.direct)return 'stillfield-mic-fit-v4-direct-waves-'+(o.headphones?'headphones':'speakers')+(o.sound===false?'-silent':'');
    const key='stillfield-mic-fit-v3-'+(o.headphones?'headphones':'speakers');
    if(o.sound===false)return key+'-silent';
    return o.score==='classic'?key:key+'-homecoming1-'+(o.mixCode||'default');
  }
  function read(o){
    if(o.hear==='single')return null;
    try{
      const data=JSON.parse(root.localStorage.getItem(profileKey(o)));
      if(!data||!Number.isFinite(data.when)||Math.abs(Date.now()-data.when)>7*86400000)return null;
      const p=data.profile;
      if(!p||!Number.isFinite(p.scale)||p.scale<.7||p.scale>1.45)return null;
      if(o.direct&&o.mouth){
        if(!p.mouth||p.feature!=='dual'||!Array.isArray(p.spread)||![3,9].includes(p.spread.length)||
          !p.spread.every(n=>Number.isFinite(n)&&n>=2)||!Array.isArray(p.contrast)||
          p.contrast.length!==p.spread.length||!p.contrast.every(n=>Number.isFinite(n)&&Math.abs(n)<=3)||
          !Array.isArray(p.blocks)||!p.blocks.every(a=>Array.isArray(a)&&a.length===p.spread.length))return null;
      }else if(p.mouth)return null;
      if(p.feature==='dual')return Array.isArray(p.blocks)&&p.blocks.length===4&&p.blocks.every(a=>Array.isArray(a)&&[3,9].includes(a.length)&&a.every(Number.isFinite))?p:null;
      if(!features.includes(p.feature)||!Number.isFinite(p.low)||!Number.isFinite(p.high)||
        !(p.low<p.high)||typeof p.inhaleLow!=='boolean')return null;
      return p;
    }catch{return null;}
  }
  function save(o,profile,report) {
    if(!profile||!report.accept)return false;
    try{
      root.localStorage.setItem(profileKey(o),JSON.stringify({profile,when:Date.now(),side:o.side}));
      return true;
    }catch{return false;}
  }
  function reset(o){try{root.localStorage.removeItem(profileKey(o));}catch{}}
  const api={fit,assess,guidedFit,mouthFit,fitMouthPairs,guidedScore,directScore,classify,read,save,reset};
  root.StillfieldCheck=api;
  if(typeof module==='object'&&module.exports)module.exports=api;
})(typeof window==='undefined'?globalThis:window);
