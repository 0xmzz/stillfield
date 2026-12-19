(function(root) {
'use strict';
const clamp=x=>Math.max(0,Math.min(1,x));
function readout(b) {
  const muted=b.phase==='unavailable', ribs=b.source==='ribs', quiet=b.quietSeconds>=.35;
  const seconds=t=>Math.max(0,t||0).toFixed(1)+' s';
  const timer=t=>{const whole=Math.floor(t+.0001);return Math.floor(whole/60)+':'+String(whole%60).padStart(2,'0');};
  if(muted)return [b.retrying?'Checking mic…':'Mic paused',
    b.retrying?'Keeping set '+b.round:'Set '+b.round+'   ·   Tracking paused   ·   Pinch to retry'];
  if(b.checkLines)return b.checkLines;
  if(b.tip)return [b.tip,'Mic active   ·   Keep the sensor hand still'];
  const sync=!ribs && b.sync<3;
  const label=b.direction==='in'?'In':b.direction==='out'?'Out':'Sound';
  const source=ribs?'Rib movement':b.single?'Mic · one sound':b.personal?'Tuned mic · estimate':b.mode==='learned'?'Mic estimate':'Mic · estimated pairs';
  const info='Set '+b.round+'    ·    '+(ribs?'':'~')+b.count+(b.count===1?' breath':' breaths');
  if(!b.ever)return [b.interference?'Filtering speech':ribs?'Tracking rib movement':b.single?'Listening for a breath':'Sync   ·   Begin with an easy inhale',
    b.silent?'Sound off   ·   Change on the home screen':'Tap for numbers    ·    Palm or hold trigger for tools'];
  const time=t=>t<1?seconds(t):timer(t);
  const suffix=b.interference?'Filtering sound':b.digitalQuiet?'Mic silent · estimate':source;
  if(b.pause==='release'||b.pause==='quiet')return [(b.single||b.pause==='quiet'?'Quiet':'After exhale')+'   '+time(b.releaseQuiet),info+'    ·    '+(b.silent?'Sound off':suffix)];
  if(b.pause==='return')return ['After return   '+time(b.returnQuiet),info+'    ·    First gap '+timer(b.releaseQuiet)];
  if(b.returning&&b.active)return ['Return   '+seconds(b.phaseTime),info+'    ·    First gap '+timer(b.releaseQuiet)];
  const phase=quiet?'Quiet'+(b.gapLabel?' '+b.gapLabel:'')+'   '+time(b.quietSeconds):b.active?
    label+'   '+seconds(b.phaseTime):
    b.lastLength?'Last sound   '+seconds(b.lastLength):'Listening';
  const line=sync&&!b.interference?'Sync '+Math.min(3,b.sync+1)+' / 3    ·    '+info:info+'    ·    '+suffix;
  return [phase,line];
}
function createLiveBreathWorld(T,anchor,water) {
  const group=new T.Group();anchor.add(group);
  group.name='Breathe · movement';
  const ball=new T.Group();group.add(ball);
  const t={value:0},fill={value:0},gain={value:0},warm={value:0},opacity={value:1};
  const drift={value:0},lift={value:0};
  const still={value:0},returning={value:0};
  const uniforms={t,fill,gain,warm,opacity,drift,lift,still,returning};
  const shell=new T.SphereGeometry(1,80,54);
  const orb=new T.Mesh(shell,new T.ShaderMaterial({uniforms,transparent:true,depthWrite:false,
    vertexShader:`varying vec3 p,n,eye;
      void main(){p=position;n=normalMatrix*normal;
      vec4 v=modelViewMatrix*vec4(position,1.);eye=-v.xyz;
      gl_Position=projectionMatrix*v;}`,
    fragmentShader:`varying vec3 p,n,eye;
      uniform float t,fill,gain,warm,opacity;
      void main(){
        float rim=1.-clamp(dot(normalize(n),normalize(eye)),0.,1.);
        float level=fill*1.94-.97;
        float y=p.y-level-(.013+.018*gain)*sin(6.*p.x+t*.97+2.*p.z)-.013*cos(9.*p.x-t*1.2);
        float submerged=1.-smoothstep(-.012,.012,y);
        float line=exp(-abs(y)*74.);
        vec3 ice=mix(vec3(.25,.87,1.),vec3(1.,.72,.35),warm);
        vec3 deep=mix(vec3(.015,.065,.15),vec3(.11,.055,.13),warm);
        vec3 c=deep+ice*(.085+.54*rim*rim);
        c+=submerged*(.21+.22*p.y+.4*exp(-abs(y)*2.1)+.09*sin(8.*p.y+2.*p.z+t*.44))*ice;
        c+=ice*(line*.61+.35*pow(rim,5.));
        float shine=pow(max(0.,dot(normalize(n),normalize(vec3(-.5,.71,.46)))),46.);
        c+=vec3(.70,.91,1.)*shine*.49+vec3(.94,.89,.76)*pow(rim,14.);
        gl_FragColor=vec4(c,(.68+submerged*.22+.10*rim)*opacity);
      }`
  }));
  orb.renderOrder=10;ball.add(orb);
  const additive={blending:T.AdditiveBlending,transparent:true,depthWrite:false};
  const halo=new T.Mesh(new T.PlaneGeometry(3.42,3.42),new T.ShaderMaterial({...additive,uniforms,
    vertexShader:`varying vec2 p;
      void main(){p=position.xy;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader:`varying vec2 p;uniform float gain,warm,opacity;
      void main(){float d=length(p);
        vec3 tint=mix(vec3(.32,.89,1.),vec3(1.,.68,.22),warm);
        gl_FragColor=vec4(tint,opacity*(.13+.34*gain)*exp(-9.*abs(d-1.)));}`
  }));
  halo.renderOrder=9;ball.add(halo);
  const tips=new T.BufferGeometry(),p=[],u=[];
  // Each pair of dots is a tick on the outer sound meter. The inner
  // sphere fills on a separate scale, based on the ongoing excursion.
  for(let i=0;i<200;i++){
    const f=i/199,a=(f-.5)*Math.PI*1.72;
    for(const r of [1.145,i%10===0?1.19:1.15]){
      p.push(Math.sin(a)*r,-Math.cos(a)*r,0);u.push(f);
    }
  }
  tips.setAttribute('position',new T.Float32BufferAttribute(p,3));
  tips.setAttribute('stepAt',new T.Float32BufferAttribute(u,1));
  const dots=new T.Points(tips,new T.ShaderMaterial({...additive,uniforms,
    vertexShader:`attribute float stepAt;varying float amount;uniform float gain;
      void main(){vec4 v=modelViewMatrix*vec4(position,1.);
        amount=1.-smoothstep(gain-.014,gain+.014,stepAt);
        gl_Position=projectionMatrix*v;gl_PointSize=1.65+amount*1.75;}`,
    fragmentShader:`varying float amount;uniform float opacity;
      void main(){vec2 v=gl_PointCoord*2.-1.;gl_FragColor=vec4(mix(vec3(.46,.79,.92),vec3(1.,.84,.49),amount),
        opacity*(.48+.38*amount)*max(0.,1.-dot(v,v)));}`
  }));
  dots.renderOrder=12;ball.add(dots);
  const specks=new T.BufferGeometry(),pts=[],props=[];
  for(let i=0;i<840;i++){
    const a=2.399963*i,w=i/840,s=Math.sin(i*31.4);
    pts.push(Math.sin(a),s,Math.cos(a));props.push(w,(i%31)/31,i%4);
  }
  specks.setAttribute('position',new T.Float32BufferAttribute(pts,3));
  specks.setAttribute('spec',new T.Float32BufferAttribute(props,3));
  const field=new T.Points(specks,new T.ShaderMaterial({...additive,uniforms,
    vertexShader:`attribute vec3 spec;uniform float gain,t,fill,warm,drift,lift,still,returning;varying vec3 c;varying float a;
      void main(){
        float theta=t*.115+6.283*spec.x+spec.z*1.57;
        float r=1.23+.72*spec.y+.16*gain+drift*(.43+.58*spec.y)-.19*lift;
        vec3 v=vec3(position.x*r,.19*sin(theta+position.z)+.31*position.x+position.y*spec.y*.14,position.z*r);
        v.y+=.11*sin(v.z*3.+t*.26+5.*fill);
        v.y+=lift*(.36+.42*spec.y)*abs(position.x)-drift*(.12+.31*spec.y);
        v.y+=.16*(drift+lift)*sin(position.x*3.+spec.z*1.57);
        // Float out over the water in the first gap, curve back up on return.
        float wave=sin(position.x*4.+t*.21+spec.z*.72);
        vec3 lake=vec3(position.x*(6.1+1.5*spec.y),
          -.22+.16*spec.z+.17*wave+position.y*spec.y*.19,position.z*1.26);
        vec3 arch=vec3(position.x*(2.45+.84*spec.y),
          .27*wave+abs(position.x)*(.32+.45*spec.z)-.56+position.y*.25,position.z*1.3);
        v=mix(v,lake,still);
        v=mix(v,arch,returning);
        vec4 mv=modelViewMatrix*vec4(v,1.);
        c=mix(vec3(.53,.91,1.),vec3(1.,.78,.44),clamp(step(.74,spec.y)+warm*.22+drift*.51-lift*.45,0.,1.));
        c=mix(c,vec3(.38,.93,.97),still*.79);
        c=mix(c,vec3(1.,.78,.46),returning*.83);
        a=(.13+.65*spec.x)*(.68+gain*.32)*(.88+.12*sin(t*.4+spec.x*15.));
        if(v.z<0.&&length(v.xy)<1.)a=0.;
        gl_PointSize=clamp(23.*(.6+spec.x*spec.x)/max(1.,-mv.z),1.,5.);
        gl_Position=projectionMatrix*mv;}`,
    fragmentShader:`varying vec3 c;varying float a;uniform float opacity;
      void main(){vec2 v=gl_PointCoord*2.-1.;gl_FragColor=vec4(c,a*opacity*max(0.,1.-dot(v,v)));}`
  }));
  field.renderOrder=11;field.frustumCulled=false;ball.add(field);
  const mirror=new T.Mesh(new T.PlaneGeometry(3.4,3.4),new T.ShaderMaterial({...additive,uniforms,
    vertexShader:`varying vec2 p;void main(){p=position.xy;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader:`varying vec2 p;uniform float t,fill,warm,opacity;
      void main(){
        float d=length(p+vec2(.073*sin(34.*p.y+.8*t)+.06*cos(57.*p.y-t),0.));
        float a=(.5+.45*sin(p.y*109.+t*.55))*(exp(-abs(d-1.)*12.)+.38*exp(-1.6*d));
        gl_FragColor=vec4(mix(vec3(.21,.79,1.),vec3(1.,.63,.32),warm),opacity*.24*a);
      }`
  }));
  mirror.renderOrder=7;group.add(mirror);
  const canvas=document.createElement('canvas');canvas.width=1152;canvas.height=216;
  const texture=new T.CanvasTexture(canvas);texture.generateMipmaps=false;texture.minFilter=T.LinearFilter;
  const text=new T.Mesh(new T.PlaneGeometry(6.6,1.24),new T.MeshBasicMaterial({map:texture,transparent:true,depthWrite:false,depthTest:false}));
  text.renderOrder=90;group.add(text);text.position.set(0,-2.14,-8.25);text.rotation.x=.22;
  const c=canvas.getContext('2d');
  // Place the opening line at the same comfortable distance as the lake HUD.
  // Its own plane keeps the live count legible from the first detected breath.
  const poem=document.createElement('canvas');poem.width=2048;poem.height=320;
  const surface=new T.CanvasTexture(poem);surface.generateMipmaps=false;surface.minFilter=T.LinearFilter;
  const verse=new T.Mesh(new T.PlaneGeometry(10.24,1.6),new T.MeshBasicMaterial({map:surface,transparent:true,depthWrite:false,depthTest:false}));
  verse.renderOrder=89;verse.position.set(0,3.47,-8.5);verse.rotation.x=-.36;verse.visible=false;group.add(verse);
  let lastLine='';
  function showVerse(lines,elapsed){
    verse.visible=!!lines;
    if(!lines)return;
    verse.material.opacity=clamp((elapsed-.24)/1.34)*clamp((9-elapsed)/1.85);
    if(lines[0]===lastLine)return;
    lastLine=lines[0];
    const ctx=poem.getContext('2d');
    ctx.clearRect(0,0,2048,320);
    const glow=ctx.createRadialGradient(1024,146,40,1024,146,1010);
    glow.addColorStop(0,'rgba(2,12,25,.66)');glow.addColorStop(.64,'rgba(2,12,25,.48)');glow.addColorStop(1,'rgba(2,12,25,0)');
    ctx.save();ctx.translate(0,125);ctx.scale(1,.17);ctx.fillStyle=glow;ctx.fillRect(0,-735,2048,1880);ctx.restore();
    ctx.textAlign='center';ctx.textBaseline='middle';ctx.shadowColor='#031222';ctx.shadowBlur=12;
    ctx.font='italic 76px Georgia,serif';ctx.fillStyle='#ffefcf';ctx.fillText(lines[0],1024,108,1930);
    ctx.font='500 43px "Segoe UI",sans-serif';ctx.fillStyle='#d5e7ee';ctx.fillText(lines[1],1024,221,1810);
    surface.needsUpdate=true;
  }
  let printed='',previous=null,glide=0;
  function paint(b){
    const lines=readout(b),key=lines.join('/');
    if(key===printed)return;printed=key;
    c.clearRect(0,0,1152,216);
    const bg=c.createLinearGradient(0,0,1152,0);
    bg.addColorStop(0,'rgba(2,10,19,0)');bg.addColorStop(.33,'rgba(2,10,19,.64)');
    bg.addColorStop(.67,'rgba(2,10,19,.64)');bg.addColorStop(1,'rgba(2,10,19,0)');
    c.fillStyle=bg;c.fillRect(0,10,1152,194);
    c.textAlign='center';c.textBaseline='middle';c.shadowColor='#020a10';c.shadowBlur=6;
    c.font='500 65px "Segoe UI",sans-serif';c.fillStyle='#ffebc5';c.fillText(lines[0],576,72,1100);
    c.font='500 42px "Segoe UI",sans-serif';c.fillStyle='#d3e2e7';c.fillText(lines[1],576,151,1080);
    texture.needsUpdate=true;
  }
  return function render(s,aspect){
    group.visible=!!s.breath;
    if(!group.visible)return;
    const b=s.breath,preview=aspect>0,narrow=preview&&aspect<1;
    showVerse(preview?null:s.verse,s.elapsed);
    const dt=previous===null||s.elapsed<previous ? .1 : Math.min(.1,s.elapsed-previous);previous=s.elapsed;
    t.value=s.elapsed;fill.value=clamp(b.fill);gain.value=clamp(b.level);
    // Both gestures use exactly the same envelope as the musical voices.
    // Ease across an early change of direction instead of snapping the orbit.
    const phrase=b.phrase,amount=phase=>!preview&&phrase&&phase===phrase.out?phrase.bloom:0;
    const follow=preview||b.phase==='unavailable'?1:1-Math.exp(-dt*7.);
    const quietBlend=preview||b.phase==='unavailable'?1:1-Math.exp(-dt*2.35);
    still.value+=((!preview&&(b.pause==='release'||b.pause==='quiet')?b.settled:0)-still.value)*quietBlend;
    returning.value+=((!preview&&b.returning?1:0)-returning.value)*quietBlend;
    drift.value+=(amount(true)*(.52+.48*(phrase?.resolve||0))-drift.value)*follow;
    lift.value+=(amount(false)-lift.value)*follow;
    const target=b.direction==='out'?1:Math.max(drift.value,returning.value*.84);
    warm.value=preview?.18:warm.value+(target-warm.value)*(1-Math.exp(-dt*3.2));
    glide=preview?0:glide+((b.phase==='quiet'?1:0)-glide)*(1-Math.exp(-dt*1.7));
    opacity.value=b.phase==='unavailable'?.22:1-.42*glide;
    const size=preview?(narrow?Math.min(.88,aspect*1.72):Math.min(1.48,aspect*.87)):.85+.48*b.fill+.13*b.level-.25*glide;
    const x=preview&&!narrow?aspect*1.87:0,y=preview?(narrow?1.44:.58):.33+.94*b.fill-.43*glide;
    ball.scale.setScalar(size);
    ball.position.set(x,y,-8.5);
    mirror.position.set(x,2*water-y,-8.5);mirror.scale.setScalar(size);
    text.visible=!preview&&!s.tools&&(s.readout||b.phase==='unavailable'||!!b.tip);
    if(text.visible)paint(b);
  };
}
root.createLiveBreathWorld=createLiveBreathWorld;
root.breathReadout=readout;
})(typeof window==='undefined'?globalThis:window);
