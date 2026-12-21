// The sky is world-locked. The water and opal have binocular parallax.
// A decoded clip, when present, is distant light on this same sphere.
constexpr const char *SKY_FS = R"GLSL(#version 300 es
precision highp float;
in vec2 uv;
layout(location=0) out vec4 C;
uniform float t,filmMix,leftF,rightF,upF,downF,cursorX,cursorY,cursorAlpha;
uniform vec4 eyeQuat;
uniform vec3 eyePos;
uniform sampler2D noiseTex,filmTex,hudTex;
uniform int night,showHud,srgb;
uniform int live;
uniform vec3 worlds;
uniform float opening,flow,pulse;
uniform vec4 breath;
uniform float drift;

float n(vec2 p){return textureLod(noiseTex,p*(1./256.),0.).r;}
float haze(vec2 p){
    mat2 m=mat2(1.62,1.32,-1.32,1.62);
    float v=.50*n(p); p=m*p;
    v+=.26*n(p); p=m*p;
    v+=.14*n(p); p=m*p;
    return v+.10*n(p);
}
vec3 sparkle(vec2 p) {
    vec2 i=floor(p),d=fract(p)-.5;
    vec3 u=fract(vec3(i.xyx)*vec3(.1031,.1030,.0973));
    u+=dot(u,u.yzx+33.33);
    u=fract((u.xxy+u.yzz)*u.zyx);
    d-=(u.xy-.5)*.76;
    float s=dot(d,d);
    float star=smoothstep(.50,1.,u.z)*(exp2(-s*324.)+.14*exp2(-s*48.));
    return star*mix(vec3(.48,.75,1.),vec3(1.,.79,.57),u.x);
}
vec3 cosmos(vec2 p,vec3 d,float sky) {
    float a=p.x,h=p.y;
    float reach=live!=0?opening-.38:0.;
    float arc=dot(d,vec3(-.44,.78,.26))-.05-.04*reach;
    vec2 q=vec2(d.x+.47*d.z,d.y-.32*d.z);
    vec2 off=vec2(t*.026,.22*reach);
    float f=haze(q*9.+off),g=haze(q*40.-off*.7);
    float band=abs(arc+.21*(f-.48)+.062*(g-.5));
    float glow=exp(-band*4.5),filaments=exp(-band*23.);
    vec3 c=mix(vec3(.024,.043,.125),vec3(.076,.235,.343),exp(-3.7*h));
    c+=mix(vec3(.14,.09,.33),vec3(.00,.36,.33),smoothstep(.19,.74,f))
        *(glow*(.42+.94*g)+.33*filaments);
    c+=vec3(.36,.61,.58)*filaments*smoothstep(.36,.80,g);
    c-=vec3(.045,.15,.13)*exp(-abs(arc+.22*f-.073)*60.)*glow;
    c+=vec3(.11,.29,.26)*exp(-h*24.);
    c+=sparkle(p*vec2(420./6.2831853,66.))*(.10+glow*.42)*sky;
    // A dark planet, with an ice-blue limb rather than a luminous disc.
    vec2 r=p-vec2(-.125,.283);
    if(live!=0)r+=(eyePos.xy+vec2(-.124,.225)*eyePos.z)/54.;
    float radius=length(r);
    float rim=radius-.178;
    float lit=clamp(.36+dot(r,vec2(4.4,-3.3)),.0,1.);
    vec3 side=mix(vec3(.025,.046,.128),vec3(.074,.21,.30),lit*lit);
    if(live!=0 && radius<.18) {
        vec2 face=r/.178;
        float z=sqrt(max(0.,1.-dot(face,face)));
        float longitude=atan(face.x,z+.0001)+t*.017;
        vec2 strata=vec2(longitude*2.,(face.y+.32*face.x)*12.);
        float cloud=haze(strata+vec2(.1*t,.68*n(strata*.36)));
        float glancing=pow(1.-z,2.)*(.46+.47*lit);
        side+=vec3(.08,.27,.39)*glancing;
        side+=vec3(.078,.149,.27)*cloud*(.34+.95*lit);
        side+=vec3(.11,.40,.48)*smoothstep(.52,.9,cloud)*lit*(.4+opening*.32);
    }
    c=mix(c,side,1.-smoothstep(-.001,.001,rim));
    c+=vec3(.221,.70,.68)*(.06+lit*lit)*(.67*exp(-abs(rim)*241.)+(.27+.18*reach)*exp(-abs(rim)*34.));
    if(live!=0){
        // The back half of the rings disappears behind the globe.
        vec2 b=mat2(.955,-.296,.296,.955)*r;
        float orbit=length(vec2(b.x,b.y*5.45));
        float band=smoothstep(.204,.238,orbit)*(1.-smoothstep(.36,.43,orbit));
        float line=.12+.21*n(vec2(115.*orbit,8.))+.18*exp(-abs(orbit-.305)*460.);
        c+=vec3(.38,.76,.98)*band*line*(.58+.52*opening)*(b.y<0.?1.:smoothstep(.176,.180,radius));
    }
    return c;
}
vec3 opal(vec2 p,vec3 d) {
    float h=p.y;
    if(live!=0){
        // The flower itself is a layered mesh in front of this sky. This
        // mist and its reflection remain visible between the petals.
        vec2 m=vec2(d.x+.48*d.z,d.y-.32*d.z);
        float vapor=haze(m*5.+vec2(.018*t,.14*opening));
        float lace=haze(m*18.+vapor*.72);
        float tier=exp(-h*4.);
        float r=length(p-vec2(0.,.295)+eyePos.xy/16.);
        float corona=exp(-abs(r-.293-.031*opening)*11.);
        vec3 c=mix(vec3(.026,.023,.099),vec3(.315,.131,.333),tier);
        c+=vec3(.315,.103,.371)*vapor*(.45+.7*lace);
        c+=vec3(.15,.168,.267)*corona*vapor;
        c+=vec3(.263,.172,.095)*exp(-h*21.);
        c+=vec3(.51,.28,.181)*exp(-r*6.2)*(.62+.52*opening);
        c+=vec3(.91,.82,.59)*exp(-r*31.);
        float arc=abs(r-.227-.063*opening);
        c+=vec3(.47,.32,.172)*(.7*exp(-arc*610.)+.3*exp(-abs(arc-.009)*480.));
        return c;
    }
    vec3 c=mix(vec3(.036,.024,.115),vec3(.42,.253,.464),exp(-h*4.2));
    vec2 mist=vec2(d.x+.39*d.z,h*2.);
    float dust=haze(mist*5.+vec2(t*.032,0.));
    c+=vec3(.25,.098,.252)*dust*exp(-h*2.);
    c+=vec3(.40,.225,.08)*exp(-h*18.);
    vec2 r=p-vec2(0.,.298)+eyePos.xy/27.;
    float rad=length(r),phi=atan(r.y,r.x);
    float blossom=smoothstep(17.,41.,t);
    c+=vec3(.49,.26,.16)*exp(-rad*5.);
    c+=vec3(.10,.135,.26)*exp(-abs(rad-.24)*17.);
    if(rad<.47) {
        float s=cos(7.*phi+.032*t);
        float b=.172+.085*blossom;
        // Interleaved shells with an offset refraction edge on each petal.
        for(int i=0;i<4;i++){
            float z=float(i);
            float j=7.*phi+.035*t+z*2.39+rad*(5.+2.*z);
            float bend=cos(j);
            float cr=b*(1.-.178*z)*(.68+.32*bend);
            float w=rad-cr;
            float thickness=.011+.013*(1.+s);
            float vein=exp(-abs(w)*480.);
            float inner=exp(-abs(w+thickness)*272.)*.32;
            float pearl=smoothstep(-.069,.004,w)*(1.-smoothstep(-.003,.003,w));
            vec3 tint=mix(vec3(.40,.71,.83),vec3(.98,.61,.27),.5+.5*sin(j+z));
            c+=tint*((.43*vein+inner)*(.66+.34*bend)+pearl*.185+.056*exp(-abs(w)*38.));
        }
        float ring=abs(rad-b-.019);
        c+=vec3(1.,.70,.29)*(.44*exp(-ring*540.)+.18*exp(-abs(ring-.008)*460.));
        c+=vec3(1.,.63,.37)*exp(-abs(rad-.044)*340.)*.42;
        c+=vec3(1.,.84,.49)*exp(-rad*49.);
    }
    return c;
}
vec3 morning(vec2 p,vec3 d) {
    float h=p.y,a=p.x;
    float rise=live!=0?.655+.19*sin(t*.041)+opening*.14:smoothstep(39.,60.,t);
    vec2 r=vec2(a,h-.017-.119*rise);
    float sun=length(r), warm=exp(-abs(a)*1.01);
    vec3 c=mix(vec3(.073,.10,.245),vec3(.43,.29,.46),exp(-1.7*h));
    c=mix(c,vec3(1.,.52,.265),exp(-h*3.1)*(.51+.49*warm));
    float cloud=haze(vec2(d.x*3.+d.z*1.6+t*.023,h*24.+3.*d.z));
    float veil=smoothstep(.38,.76,cloud)*exp(-abs(h-.26)*2.);
    c+=vec3(.32,.23,.184)*veil*(.48+.52*warm);
    if(live!=0){
        vec2 sky=vec2(d.x+.38*d.z,h*1.6);
        float plumes=haze(sky*10.+vec2(.036*t,.18*opening)+vec2(cloud,.0));
        float rim=smoothstep(.45,.82,plumes);
        float scatter=n(vec2(atan(r.x,abs(r.y)+.04)*8.+.027*t,14.));
        c+=vec3(.15,.068,.025)*scatter*exp(-sun*2.7)*(.4+.8*opening);
        c+=mix(vec3(-.081,-.075,-.02),vec3(.18,.092,.032),rim)*veil;
    }
    c+=vec3(.35,.34,.184)*exp(-sun*4.8);
    c+=vec3(.37,.32,.195)*exp(-sun*17.);
    c=min(c,vec3(1.,.892,.64));
    c=mix(c,vec3(1.24,1.116,.925),1.-smoothstep(.034,.038,sun));
    // Successive ridges, each with a different scale and mist falloff.
    for(int i=0;i<3;i++){
        float l=float(i);
        float x=8.*d.x+3.*d.z+36.*l;
        if(live!=0)x+=(8.*eyePos.x+3.*eyePos.z)/(138.-l*50.);
        float ridge=.50*n(vec2(x,7.))+.26*n(vec2(2.2*x,19.))+.14*n(vec2(x*6.,1.))+.10*n(vec2(x*22.,3.));
        ridge+=.030*(n(vec2(x*56.,8.))-.5);
        float peak=(.23-.057*l)*ridge*(.15+.85*smoothstep(.03,.58,abs(a+.026*l)));
        vec3 rock=mix(vec3(.47,.284,.39),vec3(.065,.073,.165),l*.47);
        rock+=vec3(.4,.203,.085)*exp(-abs(a)*3.)+vec3(.11,.061,.048)*exp(-h*43.);
        if(live!=0){
            float fog=exp(-h*35.)*(.43+.64*n(vec2(x+.022*t,h*13.)));
            rock+=vec3(.31,.196,.134)*fog*(.58+.41*opening);
            rock+=vec3(.19,.109,.068)*exp(-abs(peak-h)*600.)*warm;
        }
        c=mix(c,rock,1.-smoothstep(peak-.002,peak+.002,h));
    }
    c+=vec3(.28,.136,.045)*exp(-46.*h);
    return c;
}
void main() {
    vec3 v=normalize(vec3(mix(leftF,rightF,uv.x),mix(downF,upF,uv.y),-1.));
    vec3 ray=v+2.*cross(eyeQuat.xyz,cross(eyeQuat.xyz,v)+eyeQuat.w*v);
    float az=atan(ray.x,-ray.z),el=asin(clamp(ray.y,-1.,1.));
    float height=el+.062;
    float sea=max(0.,-height);
    float w=smoothstep(.0,.004,sea);
    float wave=.0,ripple=.0;
    if(height<.0){
        vec2 water=eyePos.xz+ray.xz*((1.49+eyePos.y)/max(.005,-ray.y));
        float depth=length(water);
        vec2 q=vec2(az*8.+eyePos.x*.45,depth*2.25);
        float rough=n(q+vec2(0.,-.25*t))+.55*n(2.6*q+vec2(.13*t,.39*t))-.775;
        float fine=n(q*vec2(6.7,5.1)+vec2(0.,-.5*t))-.5;
        ripple=rough+.37*fine*(1.-smoothstep(4.,12.,depth));
        wave=ripple*.12*smoothstep(.0,.26,sea);
    }
    vec2 p=vec2(az+.28*wave,max(0.,abs(height)+wave));
    vec3 d=vec3(sin(p.x)*cos(p.y),sin(p.y),-cos(p.x)*cos(p.y));
    float first=smoothstep(16.8,23.2,t),last=smoothstep(36.8,43.2,t);
    vec3 blend=vec3(1.-first,first*(1.-last),last);
    if(live!=0){blend=worlds;first=1.-worlds.x;last=worlds.z;}
    float clear=(1.-w*.9)*smoothstep(.01,.19,p.y)*(1.-smoothstep(1.18,1.51,p.y));
    vec3 rgb=vec3(0.);
    if(blend.x>.0001)rgb+=blend.x*cosmos(p,d,clear);
    if(blend.y>.0001)rgb+=blend.y*opal(p,d);
    if(blend.z>.0001)rgb+=blend.z*morning(p,d);
    if(live!=0){
        // The haze behind the subject catches the returning breath. Leave
        // the sun, horizon and the world's own timeline exactly in place.
        float glow=exp(-abs(p.y-.205)*6.5-abs(az)*1.46);
        vec3 hue=blend.x*vec3(.11,.87,.96)+blend.y*vec3(1.,.51,.85)+blend.z*vec3(1.,.68,.22);
        rgb+=glow*(hue*(.056*breath.x+.105*breath.z)+vec3(.26,.168,.069)*breath.w);
    }
    float occlusion=mix(smoothstep(.178,.181,length(p-vec2(-.125,.283))),1.,first);
    rgb+=sparkle(p*vec2(151./6.2831853,24.))*clear*(blend.x+blend.y)*occlusion*.67;
    if(filmMix>0. && t>=0.) {
        float horizon=t<20.?.255:t<40.?.219:.205;
        vec2 filmUV=vec2(p.x/1.60+.5,horizon+p.y/.685714);
        vec2 border=min(filmUV,1.-filmUV);
        float mask=smoothstep(.0,.155,border.x)*smoothstep(.0,.19,border.y);
        float age=mod(t,20.);
        float mixIn=filmMix*smoothstep(0.,2.4,age)*(1.-smoothstep(17.,20.,age));
        rgb=mix(rgb,texture(filmTex,filmUV).rgb,mask*mixIn);
    }
    if(w>0.) {
        float path=exp(-abs(az+.12*(1.-first)+wave*1.9)*(9.+12.*last));
        vec3 gleam=mix(mix(vec3(.24,.76,.93),vec3(.97,.64,.98),first),vec3(1.,.62,.21),last);
        float re=ripple+.12*sin(102.*sea+wave*38.+t*.37);
        vec3 ocean=rgb*(.77+.22*re)*exp(-1.78*sea);
        ocean+=vec3(.018,.049,.10)*(1.-exp(-3.*sea));
        ocean+=gleam*(.09+.52*smoothstep(.11,.54,re)+last*.14)*path*exp(-3.*sea);
        ocean+=gleam*.084*max(0.,re)*exp(-1.9*sea);
        if(live!=0){
            vec2 mirror=p-vec2(0.,.295);
            float echo=length(mirror)-(.139+.051*opening+.057*cos(7.*atan(mirror.y,mirror.x)+t*.037));
            ocean+=vec3(.59,.435,.291)*blend.y*exp(-abs(echo)*43.)*(.52+re*.47);
            float ring=length(vec2(az*.44,sea*1.2+wave*.21));
            float arc=ring-.205-.055*flow-.118*breath.z;
            float caustic=.5+.5*cos(ring*52.-drift*1.85-opening*3.1+re*2.);
            float lace=.5+.5*cos(ring*119.-drift*2.7+re*4.);
            float crest=mix(caustic*caustic,.34*caustic+.66*lace*lace,breath.y);
            ocean+=gleam*(.055+.16*breath.x+.24*breath.z+.16*breath.w)*crest*exp(-abs(arc)*9.);
        }
        rgb=mix(rgb,ocean,w);
    }
    if(live==0){
        rgb*=.29+.71*smoothstep(.0,2.,t)*(1.-smoothstep(57.,60.,t));
        if(t<0. && filmMix>0.){
            // The whale already has a waterline. Project its whole frame once,
            // including the wake, without the sky's mirrored lower hemisphere.
            vec2 fjord=vec2(az/1.53+.5,el/.655714+.41);
            vec2 edges=min(fjord,1.-fjord);
            float edge=smoothstep(.0,.115,edges.x)*smoothstep(.0,.128,edges.y);
            float fade=smoothstep(0.,1.,filmMix)*(1.-smoothstep(-1.35,0.,t));
            vec3 footage=texture(filmTex,clamp(fjord,vec2(.001),vec2(.999))).rgb;
            rgb=mix(rgb,footage,edge*fade);
        }
    }
    else {
        float progress=min(1.,dot(blend,vec3(1.)));
        if(progress<.9999){
            vec2 coord=vec2(1.-abs(mod(1.5-(az+.28*sin(az))/3.141593,2.)-1.),.447+1.28*(el+.065));
            vec3 lake=texture(filmTex,vec2(coord.x,1.-coord.y)).rgb;
            vec3 base=mix(vec3(.015,.03,.075),vec3(.078,.166,.216),exp(-5.*abs(el+.04)));
            lake=mix(base,lake,(1.-smoothstep(.26,.465,el))*smoothstep(-.49,-.29,el));
            rgb+=lake*(1.-progress);
        }
    }
    if(showHud!=0 && ray.z<-.01) {
        vec2 point=eyePos.xy+ray.xy*((-6.-eyePos.z)/ray.z);
        vec2 at=vec2(.5+point.x/5.5,.5-point.y/(5.5*896./1536.));
        if(all(greaterThanEqual(at,vec2(0))) && all(lessThanEqual(at,vec2(1)))) {
            vec4 hud=texture(hudTex,at);
            rgb=rgb*(1.-hud.a)+hud.rgb;
            vec3 beforeCursor=rgb;
            float d=length(point-vec2(cursorX,cursorY));
            rgb=mix(rgb,vec3(.015,.04,.05),1.-smoothstep(.064,.078,d));
            rgb=mix(rgb,vec3(1.,.84,.48),1.-smoothstep(.007,.015,abs(d-.048)));
            rgb+=vec3(1.)*(1.-smoothstep(.009,.019,d));
            rgb=mix(beforeCursor,rgb,cursorAlpha);
        }
    }
    rgb=clamp(rgb,0.,1.);
    if(night==1)rgb=vec3(dot(rgb,vec3(.31,.53,.16)),0.,0.);
    if(night==2)rgb*=vec3(1.,.75,.48);
    // Art and HUD are authored in display sRGB. Undo the swapchain's
    // automatic encoding, including for the dark tones near the lake.
    if(srgb!=0)rgb=mix(rgb/12.92,pow((rgb+.055)/1.055,vec3(2.4)),step(vec3(.04045),rgb));
    C=vec4(rgb,1.);
}
)GLSL";
