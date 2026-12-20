#pragma once
// The stone ring and split logs have analytic depth. The viewing ray only
// accumulates light through hot gas in front of the nearest solid surface.
constexpr const char *CAMP_FS = R"GLSL(#version 300 es
precision highp float;
precision highp int;
#ifndef CAMP_STEP
in vec2 uv;
out vec4 C;
#endif
uniform vec4 eyeQuat,bounds,fire;
uniform vec3 fuel;
uniform vec4 air[2];
uniform vec4 impact;
uniform float quench;
uniform vec2 gatherSoft;
uniform vec3 eyePos;
uniform float seconds;
uniform highp sampler3D grain;
uniform highp sampler2DArray surfaceTex,hearth;
uniform float rustle;
uniform highp sampler2D lakeTex;
#if defined(CAMP_STEP) || defined(CAMP_CACHED)
uniform highp sampler3D cloud;
const vec3 origin3=vec3(-1.09,.054,-1.23),extent3=vec3(2.18,1.901,1.91);
#endif
const float TAU=6.28318530718;
const vec3 seat=vec3(0.,.77,2.24);
#define wind length(air[0].xy)
#define heat fire.y
#define catchLight fire.z
#define growth fire.w
#define bed fuel.x
#define dusk fuel.y
#define rekindle fuel.z
#ifndef CAMP_STEP
const vec3 coalPos[12]=vec3[12](
    vec3(-.092,.025,.423),
    vec3(-.177,.018,.472),
    vec3(-.036,.014,.327),
    vec3(.048,.011,.504),
    vec3(-.116,.016,.29),
    vec3(.196,.017,.452),
    vec3(.31,.013,.394),
    vec3(.07,.024,.218),
    vec3(.026,.024,.405),
    vec3(-.193,.028,.356),
    vec3(.26,.028,.32),
    vec3(-.392,.057,.12));
const vec3 coalScale[12]=vec3[12](
    vec3(.097,.058,.061),
    vec3(.066,.043,.064),
    vec3(.058,.034,.038),
    vec3(.051,.036,.048),
    vec3(.073,.035,.063),
    vec3(.049,.044,.035),
    vec3(.061,.036,.042),
    vec3(.084,.057,.086),
    vec3(.066,.058,.095),
    vec3(.075,.067,.067),
    vec3(.092,.075,.09),
    vec3(.084,.079,.102));
const vec3 rockPos[15]=vec3[15](
    vec3(0.7462,0.0040,0.0503),
    vec3(0.6155,0.0092,0.3270),
    vec3(0.5102,0.0471,0.6057),
    vec3(0.1765,0.0280,0.7104),
    vec3(-0.1181,0.0461,0.7067),
    vec3(-0.4456,0.0121,0.5974),
    vec3(-0.5821,0.0205,0.4213),
    vec3(-0.7290,0.0281,0.1071),
    vec3(-0.6747,0.0379,-0.1904),
    vec3(-0.5741,0.0071,-0.4222),
    vec3(-0.3057,0.0309,-0.7102),
    vec3(-0.0454,0.0209,-0.7835),
    vec3(0.2521,0.0267,-0.7063),
    vec3(0.5509,0.0060,-0.5399),
    vec3(0.6965,0.0087,-0.2845));
const vec3 rockScale[15]=vec3[15](
    vec3(0.2339,0.1416,0.1838),
    vec3(0.1994,0.1663,0.1767),
    vec3(0.2206,0.1444,0.2180),
    vec3(0.2018,0.0801,0.1333),
    vec3(0.1464,0.0929,0.1786),
    vec3(0.1574,0.1877,0.1801),
    vec3(0.2390,0.1399,0.1362),
    vec3(0.1979,0.1854,0.2179),
    vec3(0.2370,0.1002,0.1664),
    vec3(0.1637,0.1212,0.1531),
    vec3(0.1817,0.1402,0.1778),
    vec3(0.1981,0.1647,0.1548),
    vec3(0.2192,0.0877,0.1705),
    vec3(0.1529,0.1473,0.1398),
    vec3(0.2043,0.1223,0.1498));
#endif
vec4 flux(vec3 p){return textureLod(grain,p*(1./64.),0.);}
#ifndef CAMP_STEP
float noise(vec3 p){return flux(p).r;}
float grit(vec3 p){
    return dot(vec3(noise(p),noise(p*2.53),noise(p*6.28)),vec3(.54,.28,.18));
}
float sq(float x){return x*x;}
vec3 blackBody(float x){
    x=max(0.,x);
    return vec3(1.-exp(-4.3*x),1.-exp(-1.27*x*x),1.-exp(-.51*x*x*x));
}
vec3 valley(vec3 d,float t){
    float az=atan(d.x,-d.z),el=asin(clamp(d.y,-1.,1.));
    float e=el-.026;
    float u=.5+.5*d.x*inversesqrt(max(.00001,dot(d.xz,d.xz)));
    float v=.554-e*1.28;
    if(v>.56)v+=.0018*(noise(vec3(az*24.,e*313.-.42*t,0.))-.5);
    vec3 plate=textureLod(lakeTex,vec2(u,clamp(v,.001,.999)),0.).rgb;
    float top=smoothstep(.285,.441,e);
    vec3 nightSky=mix(vec3(.032,.067,.140),vec3(.003,.012,.033),smoothstep(.41,1.3,el));
    if(top>0.){
        vec3 stars=flux(d*315.).rgb;
        nightSky+=vec3(.83,.91,1.)*smoothstep(.86,.99,stars.x)*smoothstep(.44,.8,stars.y);
    }
    vec3 col=mix(plate*vec3(.74,.82,.94),nightSky,top);
    col*=1.-.56*smoothstep(-.04,.21,-e);
    return col*(1.-.77*dusk);
}
float distanceToRay(vec3 ro,vec3 d,vec3 p){
    vec3 v=p-ro;
    return length(v-d*max(0.,dot(v,d)));
}
// Bounded ray-cylinder intersection with a separate saw-cut cap.
void timber(inout float hit,inout vec3 normal,inout vec3 wood,inout vec3 woodAxis,inout float kind,
            vec3 o, vec3 d, vec3 a,vec3 b,float radius,float id){
    vec3 axis=b-a;
    float len=length(axis);
    axis/=len;
    vec3 p=o-a;
    float da=dot(d,axis),pa=dot(p,axis);
    float A=1.-da*da,B=dot(p,d)-da*pa;
    float disc=B*B-A*(dot(p,p)-pa*pa-radius*radius);
    if(disc<=0.||A<.00001)return;
    float k=(-B-sqrt(disc))/A;
    // Break the cylinder silhouette with the same wood-space grain for
    // each eye. Re-intersect a slightly narrower local section of bark.
    if(k>hit)return;
    vec3 surface=o+d*k;
    float axial=clamp((pa+da*k)/len,0.,1.);
    float nick=.222*noise(surface*vec3(19.,48.,17.)+id)+.149*noise(surface*7.)
           +.125*abs(axial-fract(.72*id));
    disc-=A*radius*radius*nick;
    if(disc<=0.)return;
    k=(-B-sqrt(disc))/A;
    float h=pa+k*da;
    float side=sign(da);
    bool cap=h<0.||h>len;
    if(cap){
        if(abs(da)<.00001)return;
        h=da>0.?0.:len;
        // A broken edge instead of a perfectly flat factory cut.
        vec3 end=o+d*((h-pa)/da);
        float splinter=.009*noise(end*57.)+.017*noise(end*21.+id)+.021*abs(dot(end-a-axis*h,vec3(1.,2.,1.)));
        h+=side*splinter;
        k=(h-pa)/da;
    }
    if(k<.01 || k>hit)return;
    vec3 radial=(p+d*k-axis*h)/radius;
    if(cap && dot(radial,radial)>1.0-nick)return;
    vec3 tangent=normalize(cross(axis,vec3(0.,1.,0.)));
    vec2 l=vec2(dot(tangent,radial),dot(cross(tangent,axis),radial));
    // Clip a rough split face through the round. The flat face and the
    // remaining bark share a physical edge, also on the cut ends.
    float roll=1.61*id;
    vec3 splitNormal=tangent*cos(roll)+cross(tangent,axis)*sin(roll);
    float plane=.233+.36*fract(id*.37);
    if(dot(radial,splitNormal)>plane){
        float rate=dot(d,splitNormal);
        if(rate>-.0001)return;
        k=(plane*radius-dot(p,splitNormal))/rate;
        h=pa+da*k;
        if(h<0.||h>len||k>=hit||k<.01)return;
        radial=(p+d*k-axis*h)/radius;
        if(dot(radial,radial)>1.-nick)return;
        hit=k;woodAxis=axis;normal=splitNormal;
        wood=vec3(h,roll+dot(radial,cross(axis,splitNormal)),id);
        kind=4.;return;
    }
    hit=k;woodAxis=axis;normal=cap?-axis*side:normalize(radial);
    wood=cap?vec3(l,id):vec3(h,atan(l.y,l.x),id);
    kind=cap?2.:1.;
}
void stone(inout float hit,inout vec3 normal,inout float kind,vec3 o,vec3 d,
           vec3 at,vec3 scale){
    vec3 q=(o-at)/scale,v=d/scale;
    float a=dot(v,v),b=dot(q,v),det=b*b-a*(dot(q,q)-1.);
    if(det<=0.)return;
    float k=(-b-sqrt(det))/a;
    if(k<=.01||k>=hit)return;
    // Chip three sides from a rounded stone. Clipping ray intersections
    // produces a shared silhouette and actual flat faces in both eyes.
    vec3 surface=o+d*k;
    vec3 rock=(surface-at)/scale;
    vec3 grit0=flux(surface*9.+at*13.).xyz-.5;
    det-=a*(.084+.155*grit0.x+.058*(noise(surface*35.)-.5));
    if(det<=0.)return;
    k=(-b-sqrt(det))/a;
    if(k<=.01||k>=hit)return;
    vec3 face=vec3(0.);
    bool isRing=dot(at.xz,at.xz)>.28;
    {
        vec2 hv=normalize(at.xz+vec2(.09,.15));
        vec3 side=vec3(hv.x,0.,hv.y);
        vec3 crossway=vec3(-hv.y,0.,hv.x);
        vec3 cap=vec3(0.,1.,0.)+side*(1.9*scale.x-.42)+crossway*(.11+at.z*.51);
        vec3 cut=side*(sign(at.x+.14)*.92)+vec3(0.,.39,0.);
        vec3 bevel=crossway*.78+vec3(0.,.62,0.);
        vec3 ray=vec3(dot(cap,v),dot(cut,v),dot(bevel,v));
        vec3 plane=vec3(.48+scale.z-.14*at.x,.706+.16*at.z,.678-.15*at.x)+grit0*.104;
        vec3 delta=plane-vec3(dot(cap,q),dot(cut,q),dot(bevel,q));
        vec3 roots=delta/min(vec3(-.0001),ray);
        if(roots.x>k){k=roots.x;face=cap;}
        if(roots.y>k){k=roots.y;face=cut;}
        if(roots.z>k){k=roots.z;face=bevel;}
        if(k>=hit)return;
        rock=q+v*k;
        if(dot(rock,rock)>1. || any(greaterThan(ray*k-delta,vec3(.0003))))return;
    }
    hit=k;normal=normalize((rock+face*1.58+grit0*.37)/scale);kind=isRing?3.:5.;
}
// Explicit mip selection keeps grazing surfaces stable even where diverging
// rays hit different pieces of wood. Map the normals in the material's axes.
vec4 tile(vec2 q,float layer,float level){
    return textureLod(surfaceTex,vec3(q,layer),max(0.,level));
}
vec4 scan(vec2 st,float layer,float mip){
    return textureLod(hearth,vec3(st,layer),max(.0,mip));
}
// Visibility along a secondary ray to a small, moving patch of fire.
// In the ellipsoid's local frame, measure the closest point of the
// finite ray segment to the rock. Blur the edge for a finite light.
float rockShadow(vec3 p,vec3 light,int index){
    vec3 scale=rockScale[index];
    vec3 q=(p-rockPos[index])/scale;
    vec3 d=(light-p)/scale;
    float f=clamp(-dot(d,q)/max(.001,dot(d,d)),0.,1.);
    float edge=.114+f*.79;
    float c=length(q+d*f);
    return smoothstep(.91-edge,1.+edge,c)*smoothstep(.85,1.30,length(q));
}
// Test a shadow ray against a split's finite axis and its bark radius.
// Exclude the receiver itself. The penumbra broadens away from a contact.
float splitShadow(vec3 origin,vec3 light,vec3 a,vec3 b,float radius){
    vec3 u=b-a,v=light-origin,w=origin-a;
    float uu=dot(u,u),uv=dot(u,v),vv=dot(v,v),uw=dot(u,w),vw=dot(v,w);
    float h=clamp((uw*vv-vw*uv)/max(.000001,uu*vv-uv*uv),.0,1.);
    float f=clamp((h*uv-vw)/max(vv,.000001),0.,1.);
    h=clamp((uw+f*uv)/uu,0.,1.);
    vec3 point=w+v*f-u*h;
    float softness=.014+.122*f;
    return smoothstep(radius-softness,radius+softness,length(point));
}
float woodShadow(vec3 p,vec3 light,float id){
    float visibility=1.;
    if(id!=3.)visibility*=splitShadow(p,light,vec3(-.413,.103,.257),vec3(.332,.164,.162),.076);
    if(id!=4.)visibility*=splitShadow(p,light,vec3(-.327,.074,.394),vec3(-.092,.338,-.269),.066);
    if(id!=5.)visibility*=splitShadow(p,light,vec3(.405,.095,.264),vec3(-.227,.362,-.285),.069);
    if(id!=6.)visibility*=splitShadow(p,light,vec3(-.401,.153,-.104),vec3(.259,.302,.042),.061);
    return .18+.82*visibility;
}
// Cast a second, short shadow ray from the ember bed through the
// nearest crossed split. A side-dependent proxy keeps this lower light
// affordable on mobile while the main light still tests the full stack.
float coalVisibility(vec3 p,vec3 source,float id){
    bool right=(p.x>.09||id==4.)&&id!=2.;
    bool front=(p.z>.175||id==2.)&&id!=3.;
    vec3 a=front?vec3(-.413,.103,.257):right?vec3(.251,.087,-.39):vec3(-.327,.074,.394);
    vec3 b=front?vec3(.332,.164,.162):right?vec3(.116,.090,.433):vec3(-.092,.338,-.269);
    return .16+.84*splitShadow(p,source,a,b,.073);
}
vec3 material(vec3 p,vec3 n,vec3 wood,float kind,float t,float intensity,vec3 ray,float hit,vec3 axis){
    float r=length(p.xz);
    // The source of the shadows sinks into the stack when open flames
    // collapse. On release the first light comes from the heated split.
    vec3 l=vec3(.052*sin(t*2.4)+.16*air[0].z+.46*impact.w*impact.z,
                .46+.085*catchLight-.248*quench,-.03+.16*air[0].w)-p;
#ifdef CAMP_CACHED
    // Carry a slower radiance signal in the same grid as rising gas.
    // Nearby patches look toward their own side of the fire. Use two
    // heights to keep lighting soft as a thin front passes a surface.
    if(kind!=0. && kind!=5.){
        vec3 probe=mix(p,p+l,.64);
        vec3 line=(probe-origin3)/extent3;
        float fluxA=textureLod(cloud,line,0.).w;
        float fluxB=textureLod(cloud,line+vec3(.023,.055,-.014),0.).w;
        float spill=clamp(.65*fluxA+.58*fluxB,0.,1.);
        intensity*=mix(1.,.86+.58*spill,1.-dusk);
    }
#endif
    float falloff=1./(1.+3.6*dot(l,l));
    vec3 lamp=vec3(1.,.454,.169)*intensity*falloff;
    vec3 sky=vec3(.116,.155,.199)*(.58+.42*n.y)*(1.-.65*dusk);
    vec3 glow=vec3(0.);
    float shade=1.,albedo=.5;
    float lod=log2(max(.6,hit*.78)*inversesqrt(max(.095,-dot(n,ray))));
    float emberLight=1.-.14*gatherSoft.y;
    // The impact warms only the patch under the puff and leaves a short
    // decaying wake. The patch stops following the head after the puff.
    vec3 coalSource=vec3(.79*impact.w,.099,.156+.068*impact.z);
    vec3 gap=p-coalSource;
    float bell=1./(1.+dot(gap,gap)*15.);
    float fan=impact.z*bell*(1.-.68*dusk)*(1.+.21*quench);
    emberLight*=1.+.44*fan;
    if(kind==0.){
        float dirt=noise(p*5.7);
        vec4 gritA=scan(p.xz*.696,2.,lod-.14);
        vec4 gritB=vec4(.45,.5,.5,0.);
        if(r<.66)gritB=tile(p.xz*1.56,2.,lod+.11);
        n=normalize(n+vec3(gritA.g-.54,0.,gritA.b-.45)*2.13);
        albedo=(.063+.86*gritA.r*gritA.r)*(.53+.7*dirt)*(.53+1.32*gritA.a);
        // Beyond the close contact shadows the broad penumbra
        // changes very slowly. Avoid three shape tests per distant ray.
        if(r>1.55){
            float ground=max(.0,dot(n,normalize(l)));
            return albedo*.44*(sky+lamp*(.86+.22*gritA.a)*(.24+1.96*ground));
        }
        if(r>.57){
            // Only neighbours of the ray's azimuth can overlap this short
            // segment. The rest of the ring cannot cast onto this point.
            float a=fract(atan(p.z,p.x)/TAU)*15.;
            int i=int(floor(a+.42))%15;
            vec3 source=p+l;
            float visible=rockShadow(p,source,i)*rockShadow(p,source,(i+1)%15)*rockShadow(p,source,(i+14)%15);
            shade=mix(.19+.81*visible,.44,smoothstep(1.19,1.55,r));
            sky*=.47+.53*smoothstep(.70,1.1,r);
            lamp*=.86+.22*gritA.a;
        }else shade=.08;
        if(r<.61){
            float coals=grit(p*vec3(21.,9.,24.)+1.8);
            float ash=gritA.r;
            float lit=smoothstep(.325,.69,coals+.19*ash-.15*gritB.r);
            float rim=1.-smoothstep(.22,.585,r+.15*(dirt-.5));
            float buried=smoothstep(.21,.66,.36*gritB.a+.28*gritB.r+.21*ash+.25*gritA.a);
            float firebed=lit*rim*(.36+.44*fan+.46*heat+.18*catchLight+.52*dusk+.29*bed+.16*noise(vec3(p.xz*4.,t*.74)));
            firebed*=.19+1.17*buried;
            glow=blackBody(firebed)*(.38+.41*ash+.32*gritB.a)*emberLight;
            albedo+=.45*sq(1.-lit)*ash;shade+=.51*ash;
        }
    }else if(kind==3.||kind==5.){
        float rock=noise(p*12.);
        if(kind==5.){
            // Char fragments radiate from a hot underside. Scatter flecks
            // of pale ash on top and soften the heat around each fracture.
            vec3 c=flux(p*vec3(19.,35.,18.)+.31*rock).rgb;
            vec2 uv=vec2(p.x-.26*p.z,p.z-.77*p.y)+.016*(c.xz-.5);
            vec4 coal=tile(uv*1.63,1.,lod+.08);
            vec4 dust=scan(uv*1.74,2.,lod+.18);
            float smoulder=noise(vec3(p.xz*15.,.41*t));
            float split=smoothstep(.15,.80,coal.a);
            float under=1.-smoothstep(.013,.079,p.y+.043*(c.y-.5));
            float ash=smoothstep(.27,.69,.76*dust.r+.29*dust.a+.22*n.y-.19*under);
            float fleck=smoothstep(.27,.71,.47*c.r+.39*rock+.15*dust.a+.17*under);
            float power=(.17+.44*fan+.28*bed+.31*dusk+.23*rekindle+.21*heat+.17*catchLight)*
                (.19+.42*under+.22*c.g+.45*smoulder+.33*split+.15*fleck);
            vec3 base=mix(vec3(.051,.039,.037),vec3(.39,.34,.30),ash*ash);
            base*=(.28+1.6*coal.r)*(.42+.64*c.y)*(.24+.54*intensity)*(1.-.7*split);
            float seam=smoothstep(.13,.74,.46*split+.36*fleck+.49*under-.27*ash+.24*dust.a);
            float exposed=.16+.64*seam+.31*split+.15*dusk;
            return base+blackBody(.87*power*power)*exposed*emberLight;
        }
        // Triplanar scan projection follows each exposed face. The smooth
        // lighting normal and the sharp mineral relief have different scales.
        vec3 q=p*.97+vec3(.1,.5,.75);
        vec3 w=n*n;w*=w;w/=dot(w,vec3(1.));
        vec4 ax=scan(q.yz,1.,lod+.22),ay=scan(q.zx,1.,lod+.22),az=scan(q.xy,1.,lod+.22);
        vec4 chip=ax*w.x+ay*w.y+az*w.z;
        vec3 slope=vec3(0.,ax.gb-.5)*w.x+vec3(ay.b-.5,0.,ay.g-.5)*w.y+vec3(az.gb-.5,0.)*w.z;
        vec3 mineral=flux(p*vec3(21.,44.,19.)+rock).rgb-.5;
        vec3 face=n;
        n=normalize(n+slope*1.76+.31*mineral);
        float slopeLight=max(0.,dot(n,normalize(l)));
        float inner=max(0.,dot(face,normalize(vec3(0.,.20,0.)-p)));
        float side=.49+.51*noise(vec3(p.xz*4.6,7.));
        float grit=clamp((chip.r-.12)*2.34,.10,1.12)*(.54+.83*chip.a);
        float bottom=.085+.915*smoothstep(-.005,.082,p.y+.032*(chip.a-.48));
        float litSide=smoothstep(-.18,.56,dot(face,normalize(l)));
        vec3 reflection=vec3(1.,.61,.26)*pow(max(.0,dot(n,normalize(normalize(l)-ray))),15.)*.16;
        vec3 light=sky*(.52+.58*max(.0,face.y))+
            lamp*(.078+2.21*litSide*slopeLight)+reflection*litSide*intensity;
        vec3 hot=vec3(.45,.084,.013)*inner*inner*(.17+.54*bed+.37*heat+.32*dusk);
        float exposed=coalVisibility(p+.006*face,coalSource,0.);
        float bounce=max(0.,dot(n,-gap)*inversesqrt(max(.002,dot(gap,gap))));
        hot+=vec3(1.,.303,.071)*bounce*exposed*bell*(.28+1.85*impact.z+.73*bed+.59*dusk);
        return (light+hot)*grit*side*bottom;
    }else{
        // Each split has a different lighting point and ignition threshold.
        // The small splints at the front burn first. The outside ends of
        // larger logs retain dark bark even when the centre is fully alight.
        float id=wood.z;
        float small=step(6.5,id);
        float delay=id>6.5?(id==7.?-.47:-.12):
                    id==4.?.07:id==1.?.22:id==6.?.34:id==3.?.51:id==2.?.67:.86;
        float mottling=grit(p*11.+id);
        float distanceFromStart=length(p.xz-vec2(-.106,.084))+.16*(mottling-.5);
        float advance=bed+.15*growth+.10*heat+.28*rekindle;
        float reach=smoothstep(-.19,.15,advance-delay-.88*distanceFromStart);
        float front=1.-smoothstep(.135,.587,r+.29*(mottling-.5)+.055*sin(id*3.1));
        float burning=reach*front;
        float crust=grit(p*34.);
        // Heat stays in the split seams, under the log, and where the
        // combustion front is advancing. Char facing the viewer stays dark.
        vec3 toLight=normalize(l);
        vec3 geometric=n;
        float contact=woodShadow(p+n*.005,p+l,id);
        float facing=max(.0,dot(n,toLight));
        float hotSide=max(.0,dot(n,normalize(vec3(-.036,.14,.012)-p)));
        float emberRay=coalVisibility(p+.004*n,coalSource,id);
        float emberFacing=max(0.,dot(n,-gap)*inversesqrt(max(.002,dot(gap,gap))));
        vec3 reflected=vec3(1.,.274,.048)*bell*emberRay*(.082+.92*emberFacing)*
            (.18+.48*bed+.53*dusk+.39*rekindle+2.35*impact.z);
        float emberMode=smoothstep(.19,.86,dusk+.31*rekindle);
        if(kind==2.){
            vec2 cut=wood.xy+vec2(.157*sin(id*3.),.19*cos(id*1.7));
            float rr=length(cut)+.086*(crust-.5);
            float aa=atan(cut.y,cut.x);
            vec4 cutgrain=scan(wood.xy*.19+.159*id,0.,lod-.64);
            float rings=(rr+.081*(mottling-.5))*(57.+27.*fract(id*.312));
            float band=.62+.066*sin(rings+crust)+1.13*(cutgrain.r-.27)+.22*(crust-.5);
            float crack=1.-smoothstep(.004,.045,abs(sin(aa*(1.71+fract(id*.3))+sin(id+aa*3.)*.45)
               *rr+.061*(crust-.52)));
            float rim=smoothstep(.49,.81,length(wood.xy)+.22*(cutgrain.a-.6));
            float face=band*(.37+.82*cutgrain.a)*(1.-.91*crack)*(1.-rim*.66);
            float dark=smoothstep(.06,.68,burning+.16*bed);
            vec3 cutLight=vec3(.69,.46,.28)*(.21+sky+lamp*contact*(.23+1.6*facing));
            cutLight+=vec3(.27,.064,.014)*smoothstep(.012,.115,.145-p.y)*(.24+heat+.28*bed);
            float lowHeat=(.49*crack+.34*rim)*(.26+.68*burning)*(.42+.47*heat);
            return (cutLight+reflected)*face*(1.-dark*.77)+blackBody(lowHeat*lowHeat)*emberLight*
                (.19+.76*emberMode+.23*hotSide)*(.27+.66*crust);
        }else{
            vec2 grainUV=vec2(wood.x*(1.71+.042*id),wood.y*(small>.5?1.:2.)/TAU);
            grainUV.y+=(.095*mottling+.019*crust)*(kind==4.?1.:.42);
            grainUV+=vec2(.33,.149)*id;
            vec4 raw=tile(grainUV,0.,lod+.05);
            vec4 charred=tile(grainUV*vec2(.73,.5)+.48,1.,lod-.15);
            vec2 uvWood=vec2(wood.y/TAU,wood.x*(1.48+.38*small))+.167*id;
            vec4 pine=scan(uvWood,0.,lod+.63);
            vec3 across=cross(n,axis);
            float splitFace=kind==4.?1.:0.;
            float scorch=smoothstep(.04,.82,burning+.16*bed+.10*rekindle+.22*(mottling-.5));
            vec2 barkBump=mix(pine.bg-.5,raw.gb-.5,splitFace*.7);
            vec2 bump=mix(barkBump,charred.gb-.5,scorch*.75);
            n=normalize(n+(axis*bump.x+across*bump.y)*2.12);
            float faceLight=max(0.,dot(n,toLight));
            float fibre=tile(grainUV*vec2(1.6,2.),0.,lod+.99).r;
            vec3 bark=vec3(.51,.349,.212)*max(.06,2.77*pine.r-.14)*(.43+.79*pine.a);
            vec3 sapwood=vec3(.67,.433,.237)*(.11+1.52*raw.r)*(.63+.84*fibre)*(1.-.63*raw.a);
            sapwood*=.36+.96*pine.r+.22*pine.a;
            bark=mix(bark,sapwood,splitFace);
            float ash=smoothstep(.37,.71,.49*crust+.3*charred.r+.21*mottling+.09*n.y);
            ash*=.31+.46*dusk+.23*bed;
            vec3 charColor=mix(vec3(.066,.06,.054),vec3(.518,.509,.477),ash);
            charColor*=(.235+1.4*charred.r)*(1.-.74*charred.a)*(.58+1.22*pine.r);
            vec3 face=mix(bark,charColor,scorch);
            float ambient=.39+.61*smoothstep(.021,.20,p.y);
            vec3 bounce=vec3(.125,.098,.081)+sky*.86+vec3(1.,.449,.15)*intensity*contact*
               (.085+1.52*faceLight*smoothstep(-.13,.53,dot(geometric,toLight)));
            float edgeLight=pow(1.-clamp(dot(-ray,geometric),0.,1.),3.);
            bounce+=vec3(.53,.13,.028)*(.48+heat)*(hotSide*.83+.42*edgeLight);
            face*=(bounce+reflected)*ambient;
            float path=smoothstep(.03,.87,rekindle-r*.82+.10*crust);
            float pulse=.60+.40*noise(vec3(p.xz*12.,t*.38+id));
            float hot=(.42+.71*fan+.37*heat+.26*catchLight+.38*dusk+.39*path+.18*small)*pulse;
            float pocket=smoothstep(.23,.71,.36*mix(raw.r,charred.r,scorch)+.36*mottling+.28*crust);
            float seam=smoothstep(.18,.79,charred.a)*(.52+.70*crust)+.065*raw.a;
            float coal=burning*hot*(.019+.18*pocket+seam*(.92+.83*pocket));
            float open=smoothstep(.31,.73,.53*crust+.47*mottling+.17*hotSide);
            float fissure=smoothstep(.41,.89,charred.a+.16*(raw.a-.33));
            float source=.34+.65*hotSide+.27*edgeLight+.21*small;
            float activeHeat=burning*hot*(.04+source)*(.045+.32*open+fissure*(.59+1.62*open));
            // A jet can expose veins on the underside of a split without
            // making the entire upper bark light up like the coal bed.
            float sheltered=clamp(.19+.37*hotSide+.35*open+.24*small+.17*crust,.0,1.);
            float vein=coal*sheltered*(.52+.47*emberFacing);
            float fluxHeat=mix(mix(activeHeat,coal,emberMode),vein,quench);
            vec3 ember=blackBody(fluxHeat*fluxHeat*1.19)*(.27+.51*pocket+.19*seam);
            return face+(ember+burning*vec3(.098,.014,.003)*hot*mix(source,1.,emberMode))*emberLight;
        }
    }
    float light=max(0.,dot(normalize(l),n));
    return glow+albedo*shade*(sky+lamp*(.24+1.96*light));
}
// Advect different heights with the recent velocity at that height. Rising
// fuel sheets wrinkle, thin and break apart in a shared 3D noise field.
#endif

// In Quest builds the field is evolved once, then sampled from both eyes.
// The same emitter is evaluated directly by the offline WebGL2 preview.
struct Plume {
    float spread,h,gather,force;
    vec2 base,stream,tip,shift,space;
    vec3 mid,box;
};
Plume plume(){
    Plume s;
    s.spread=clamp(bed+.17*growth+.23*heat+.18*catchLight,0.,1.);
    s.base=air[0].xy;s.stream=air[0].zw;s.tip=air[1].xy;
    s.force=min(1.,1.11*length(mix(s.base,s.stream,.54)));s.gather=gatherSoft.x;
    float burning=.476+.354*s.spread+.042*growth+.156*catchLight*(1.-quench);
    // A side hit leaves the far side standing. A central jet flattens
    // the front and splits around the wood.
    float sideHit=min(1.,abs(impact.x)*3.23);
    float bend=1.-(.46-.27*sideHit)*s.force+.10*air[1].z+.065*s.gather;
    s.h=burning*bend*(1.-.81*quench)*(1.-.79*dusk)+.065*rekindle;
    s.shift=vec2(-.112,.141)*(1.-s.spread);
    // A surviving tongue starts near the hot patch then spreads to the
    // other splits as the fuel front is re-established.
    s.shift.x+=.56*impact.w*impact.z*quench;
    vec2 top=(.24*s.stream+.52*s.tip)*vec2(1.16,1.);
    float extent=.088+.631*s.h;
    s.mid=vec3(s.shift.x+.45*top.x,extent+.07,s.shift.y+.42*top.y);
    s.space=vec2(.281+.144*s.spread,.27+.119*s.spread)+.53*abs(top)+.08*abs(s.stream-s.tip);
    s.box=vec3(s.space.x,extent,s.space.y);
    return s;
}
#ifndef CAMP_CACHED
vec4 emitter(Plume s,vec3 p,float t,out vec3 velocity){
    float spread=s.spread,h=s.h,gather=s.gather,force=s.force;
    vec2 base=s.base,stream=s.stream,tip=s.tip,shift=s.shift,space=s.space;
    vec3 mid=s.mid;
    velocity=vec3(0.,.77,0.);
    float flare=.053*sin(2.86*t)+.043*sin(6.26*t+1.5);
    float L=smoothstep(.24,.62,spread),R=smoothstep(.53,.88,spread);
    float F=smoothstep(.13,.5,spread),B=smoothstep(.35,.8,spread);
    // Wide mouth jet sampled in the local cross-section of the plume.
    // Back-project to approximate the source location of an advected tip.
    float lift0=smoothstep(.15,.80,p.y);
    float dx=p.x-.33*lift0*stream.x-impact.x;
    float dy=p.y-impact.y;
    float width=.15+.105*force+.047*lift0;
    float fan=1./(1.+(dx*dx+.39*dy*dy)/(width*width));
    float off=clamp(abs(impact.x)*3.23,.0,1.);
    float localForce=force*fan;
    float y=max(.0,(p.y-.136)/max(.029,h*(1.-(.13+.068*off)*localForce)));
    float lo=smoothstep(.035,.49,y),hi=smoothstep(.31,1.19,y);
    // At the logs the hit is local. Aloft the same moving air entrains
    // its neighbours, so the far flame doesn't lean the opposite way.
    float contact=mix(.28+.88*fan,.86+.40*fan,lo*off);
    vec2 jet=mix(mix(base,stream,lo),tip,hi)*contact;
    vec2 q=p.xz-shift;
    // A gust meets the near face first, then curls around the logs.
    float exposed=clamp(.88+.68*q.y+.53*q.x*jet.x,.5,1.22);
    q-=(.115*base*lo+.227*stream*lo+.442*tip*hi)*exposed*contact*vec2(1.33,1.);
    // The fastest part of the jet is transparent. Heated gas curls up
    // from both sides of the channel as it reaches the back of the pit.
    q.x-=clamp(dx*8.,-1.,1.)*.13*localForce*lo;
    float r2=dot(q,q);
    if(r2>.236||p.y<.071||y>1.61)return vec4(0.);
    q*=1.+gather*(.135+.23*lo);
    vec3 f=vec3(q.x,y,q.y);
    vec4 cell=flux(f*vec3(5.1,2.4,4.7)-vec3(.11,1.89,-.071)*t)-.5;
    vec3 drift=cell.xyz*(.154+(.23+.135*force)*min(y,1.2));
    vec4 ripple=flux((f+drift)*vec3(11.6,5.6,11.)-vec3(-.25,4.37,.11)*t)-.5;
    // The advancing front divides at the crossed timber. The wake is
    // narrower for a soft puff and shifts with the incoming direction.
    vec2 side=vec2(-jet.y,jet.x);
    float split=dot(q-vec2(impact.x,.01),side);
    q-=side*(.138*clamp(split*12.,-1.,1.)+.094*cell.x)*lo;
    // Voice energy only agitates the thin upper sheet. It cannot change
    // fuel, heat, the core velocity, or the detector.
    float flutter=rustle*lo*(.045*sin(t*19.+y*4.)+.086*ripple.g);
    vec2 w=q+drift.xz*.78+.078*ripple.xz;
    w+=side*(.18*ripple.y+.24*cell.w)*lo+vec2(flutter,flutter*.29);
    vec4 curls=flux((f+.12*cell.rgb+.062*ripple.rgb)*vec3(27.,13.,25.)-vec3(0.,10.8,0.)*t)-.5;
    float detail=curls.x;
    float turbulent=.63*cell.w+.39*ripple.y+.19*detail;
    float buoy=y+turbulent+flare;
    float foot=1.-.44*smoothstep(.16,1.1,y);
    vec2 p1=w-vec2(-.221,.086)*foot,p2=w-vec2(.237,-.064)*foot;
    vec2 p3=w-vec2(.078,.173)*foot,p4=w-vec2(-.123,-.195)*foot;
    // Thin folds follow the long axis of each split. They lose material
    // at different rates as they rise, curl, and pinch off.
    float outer=max(.114-length(vec2(p1.x+.5*p1.y,1.48*p1.y))+.09*cell.y-.26*(1.-L)-.166*buoy,
                    .118-length(vec2(1.38*p2.x-.42*p2.y,p2.y))-.082*ripple.x-.26*(1.-R)-.173*buoy);
    float inner=max(.088-length(vec2(p3.x,1.74*p3.y+.48*p3.x))-.063*cell.x-.22*(1.-F)-.165*buoy,
                    .116-length(vec2(.84*p4.x,1.48*p4.y-.4*p4.x))+.07*cell.w-.19*(1.-B)-.138*buoy);
    float root=.097+.022*spread-.127*buoy-length(vec2(w.x+.34*w.y,1.16*w.y));
    float core=max(max(inner,outer),root)+.059*detail+.053*cell.r+.029*curls.g;
    float veil=(1.-smoothstep(.85,1.4,y))*(1.-smoothstep(.69,1.31,buoy))*(1.-.81*dusk);
    veil*=1.-smoothstep(.107,.225,r2);
    vec2 rim=abs(p.xz-mid.xz)/space;
    veil*=1.-smoothstep(.82,1.,max(rim.x,rim.y));
    float edge=1.-smoothstep(.003,.029,abs(core-.006));
    float sheath=smoothstep(-.013,.018,core);
    float wick=smoothstep(.084,.202,p.y);
    float density=(.25*sheath+.96*edge)*veil*wick*(1.-(.72-.57*off)*localForce*lo);
    // The stream strips reacting gas from exposed wood. Low, sheltered
    // pockets can continue to burn under the crossed logs.
    density*=1.-quench*(.59+.27*fan+.13*lo);
    float temp=clamp(.304+core*3.23+.595*(1.-buoy)+.166*edge+.23*detail+.085*heat,.05,1.49);
    float soot=smoothstep(.51,1.02,p.y)*(1.-smoothstep(1.05,1.7,p.y))*
        (1.-smoothstep(.02,.35,length(w))) * max(0.,.34+1.27*cell.w+.74*ripple.y);
    // Turbulence carries heat up and around the individual burning splits.
    vec2 flow=jet*(1.27+.54*lo)+side*clamp(split*5.,-.76,.76)*lo+.73*cell.xz+.39*ripple.xz-.64*q;
    velocity=vec3(flow.x,.52+.61*temp+.53*cell.y+.28*air[1].z,flow.y);
    return vec4(min(1.,density),temp*.625,soot,min(1.,density*temp*1.63));
}
#endif
#ifdef CAMP_STEP
layout(local_size_x=4,local_size_y=4,local_size_z=4) in;
layout(rgba8,binding=0) writeonly uniform highp image3D evolved;
uniform float timeStep;
void main (){
    ivec3 cell=ivec3(gl_GlobalInvocationID);
    vec3 p=origin3+extent3*((vec3(cell)+.5)/vec3(imageSize(evolved)));
    Plume s=plume();
    vec4 next=vec4(0.);
    if(all(lessThan(abs(p-s.mid),s.box))){
        vec3 velocity;
        next=emitter(s,p,seconds,velocity);
        if(timeStep>0.){
            // Backtrace the transport field. The bottom is continuously
            // supplied by the logs. Older tongues rise, shear and cool.
            vec4 incoming=textureLod(cloud,(p-velocity*timeStep-origin3)/extent3,0.);
            float age=smoothstep(.17,.69,p.y);
            float memory=exp(-timeStep*(mix(54.,20.,age)+45.*quench));
            float old=incoming.x*memory;
            float fresh=next.x*(1.-memory);
            float mass=old+fresh;
            float temperature=(old*incoming.y+fresh*next.y)/max(.002,mass);
            next.x=max(.96*mass,next.x*(.82-.24*age));
            next.y=mix(next.y,temperature,clamp(old/max(.03,mass),0.,1.));
            next.z=mix(next.z,incoming.z,memory*.81);
            next.w=mix(next.w,incoming.w,exp(-timeStep*(8.6+21.*quench)));
        }
    }
    imageStore(evolved,cell,next);
}
#else
vec3 flame(vec3 ro,vec3 rd,vec3 bg,float hit,float t){
    Plume s=plume();
    vec3 inv=mix(vec3(-1.),vec3(1.),step(vec3(0.),rd))/max(abs(rd),vec3(.00001));
    vec3 a=(s.mid-ro)*inv,span=abs(inv)*s.box;
    vec3 near=a-span,far=a+span;
    float start=max(.0,max(near.x,max(near.y,near.z)));
    float finish=min(hit,min(far.x,min(far.y,far.z)));
    if(start>=finish)return bg;
#ifdef CAMP_LOW
    const int steps=14;
#elif defined(CAMP_CACHED)
    const int steps=19;
#else
    const int steps=36;
#endif
    // Cull the empty corners above the fuel before sampling the field.
    float minY=ro.y+min(start*rd.y,finish*rd.y);
    float bound=mix(s.space.x,.285+.51*abs(s.tip.x),smoothstep(.59,1.16,(minY-.136)/s.h));
    if(abs(ro.x-s.mid.x+(start+finish)*.5*rd.x) > bound+.5*(finish-start)*abs(rd.x))return bg;
    // The projected plume is a slanted column, not the full enclosing
    // box. Reject rays that miss it, including on long lateral gusts.
    float midRay=(start+finish)*.5;
    float liftAt=smoothstep(.03,1.04,(minY-.136)/s.h);
    vec2 spread=vec2(.274+.178*s.spread,.261+.165*s.spread);
    vec2 dist=abs(ro.xz+midRay*rd.xz-s.shift-(.28*s.stream+.40*s.tip)*liftAt);
    if(any(greaterThan(dist,spread+(.5*(finish-start))*abs(rd.xz)+.19*abs(s.tip))))return bg;
    float st=(finish-start)/float(steps);
    mediump vec3 color=vec3(0.);
    mediump float tr=1.,fume=0.;
    vec3 p=ro+rd*(start+.49*st);
    for(int i=0;i<steps;i++,p+=rd*st){
#ifdef CAMP_CACHED
        // Restore small curls lost to interpolation on the transport grid.
        // Evaluate this in the same world coordinates in each eye.
        mediump vec4 eddy=flux(p*vec3(19.2,9.3,17.1)-vec3(.39,8.2,-.13)*t)-.5;
        float lift=smoothstep(.15,.83,p.y);
        vec3 swept=p+eddy.xyz*(.031+.053*lift);
        mediump vec4 hot=textureLod(cloud,(swept-origin3)/extent3,0.);
        // Concentrate light in the folds of the reaction sheet.
        mediump float density=max(0.,(hot.x-.113-.057*lift+.093*eddy.w)*(1.76+1.46*eddy.w));
        hot.y+=.31*eddy.y+.048*lift;
#else
        vec3 velocity;
        vec4 hot=emitter(s,p,t,velocity);
        float density=hot.x;
#endif
        mediump float temp=max(0.,hot.y*1.60);
        mediump float gold=temp*temp;
        mediump vec3 light=vec3(3.12,.296,.009)*temp+vec3(.53,1.38,.49)*gold*gold;
        light+=vec3(.068,.143,.54)*(1.-smoothstep(.132,.274,p.y))*(1.-min(1.,temp));
        mediump float opacity=min(.82,st*7.42*density);
        color+=tr*opacity*light;
        tr*=1.-opacity;
        fume+=st*hot.z;
    }
    vec3 outColor=bg*tr*tr+vec3(1.)-exp(-color*1.24);
    return mix(outColor,vec3(.45,.414,.43),min(.26,fume*.47));
}
void main(){
    vec3 v=normalize(vec3(mix(bounds.xz,bounds.yw,uv),-1.));
    vec3 d=v+2.*cross(eyeQuat.xyz,cross(eyeQuat.xyz,v)+eyeQuat.w*v);
    vec3 o=eyePos+seat;
    float t=seconds;
    float lit=(.66+.61*bed+.24*growth+.44*catchLight+.28*heat-.17*wind
        +.083*sin(2.61*t+1.83*sin(1.9*t))+.057*sin(5.41*t+2.18))*(1.-.78*dusk)+.25*rekindle;
    lit*=1.-.87*quench;
    float hit=1000.,kind=-1.;
    vec3 n=vec3(0.,1.,0.),wood=vec3(0.),axis=vec3(1.,0.,0.);
    if(d.y<-.001){
        float ground=-o.y/d.y;
        vec3 g=o+d*ground;
        float r=length(g.xz);
        if(r<3.66||(r<4.64&&r<3.66+.77*noise(g*2.)+.19*noise(g*18.))){
            hit=ground;kind=0.;
        }
    }
    vec3 toward=vec3(0.,.10,0.)-o;
    vec3 offset=toward-d*dot(d,toward);
    if(dot(offset,offset)<1.07){
        if(abs(offset.y)<.167+abs(d.y)*1.01){
            for(int i=0;i<15;i++)stone(hit,n,kind,o,d,rockPos[i],rockScale[i]);
        }
        if(distanceToRay(o,d,vec3(0.,.21,0.))<.71){
        timber(hit,n,wood,axis,kind,o,d,vec3(-.43,.101,-.29),vec3(.415,.118,-.139),.114,1.);
        timber(hit,n,wood,axis,kind,o,d,vec3(.251,.087,-.39),vec3(.116,.090,.433),.098,2.);
        timber(hit,n,wood,axis,kind,o,d,vec3(-.413,.103,.257),vec3(.332,.164,.162),.096,3.);
        timber(hit,n,wood,axis,kind,o,d,vec3(-.327,.074,.394),vec3(-.092,.338,-.269),.094,4.);
        timber(hit,n,wood,axis,kind,o,d,vec3(.405,.095,.264),vec3(-.227,.362,-.285),.087,5.);
        timber(hit,n,wood,axis,kind,o,d,vec3(-.401,.153,-.104),vec3(.259,.302,.042),.073,6.);
        timber(hit,n,wood,axis,kind,o,d,vec3(-.27,.175,.332),vec3(.109,.313,-.125),.042,7.);
        timber(hit,n,wood,axis,kind,o,d,vec3(-.364,.07,.29),vec3(.129,.217,.34),.029,8.);
        {
            if(distanceToRay(o,d,vec3(-.041,.039,.249))<.506){
                for(int i=0;i<12;i++)stone(hit,n,kind,o,d,coalPos[i],coalScale[i]);
            }
        }
        }
    }
    vec3 col;
    if(kind<0.)col=valley(d,t);
    else{
        vec3 p=o+d*hit;
        col=material(p,n,wood,kind,t,lit,d,hit,axis);
        if(kind==0.&&dot(p.xz,p.xz)>4.41)col=mix(col,valley(d,t)*.57,smoothstep(2.1,4.3,length(p.xz)));
    }
    // Broad phase for the two eye rays. Most of the image never comes
    // close to the transport grid, even for the widest crosswind.
    vec3 reach=toward+vec3(0.,.58,0.);
    vec3 miss=reach-d*dot(reach,d);
    float radius=1.09+.79*max(length(air[0].zw),length(air[1].xy));
    if(dot(miss,miss)<radius*radius)col=flame(o,d,col,hit,t);
    float halo=distanceToRay(o,d,vec3(.19*air[0].z,.46-.248*quench,-.03+.19*air[0].w));
    col+=vec3(1.,.345,.061)*lit*(.152*exp(-2.87*halo)+.136*exp(-9.2*halo));
    float breathGlow=distanceToRay(o,d,vec3(impact.w,.189,.221));
    col+=vec3(.33,.077,.012)*impact.z*exp(-7.8*breathGlow);
    float cinder=distanceToRay(o,d,vec3(-.13+.14*rekindle,.205,.157));
    col+=vec3(1.,.206,.026)*(.19*dusk+.12*heat+.15*rekindle)*exp(-4.3*cinder)*(1.-.14*gatherSoft.y);
    C=vec4(displayColor(col),1.);
}
#endif
)GLSL";

constexpr const char *SPARK_VS=R"GLSL(#version 300 es
precision highp float;
precision highp int;
uniform vec4 eyeQuat,bounds,fire;
uniform vec3 fuel;
uniform vec4 air[2];
uniform vec4 impact;
uniform vec2 gatherSoft;
uniform vec3 eyePos;
uniform float seconds;
out vec2 spot;
out float glow;
float seed(float id){return fract(sin(id*63.271+4.62)*8174.31);}
void main(){
    float i=float(gl_VertexID/6);
    float blast=length(air[0].xy);
    int ix=gl_VertexID%6;
    spot=vec2(ix==1||ix==2||ix==4?1.:-1.,ix==2||ix==4||ix==5?1.:-1.);
    float speed=.37+.41*seed(i+8.);
    float q=fract(seconds*speed+seed(i));
    float k=q/speed;
    float travel=.32+q*(.65+.35*fuel.x)*(1.-.66*fuel.y)*(.53+1.54*seed(i+11.));
    float drift=.08*sin(4.*k+i)+.048*sin(7.*k+i*1.817);
    vec2 jet=mix(air[0].zw,air[1].xy,smoothstep(.05,.6,q));
    vec2 swirl=vec2(drift,.092*cos(3.7*k+i*4.63));
    vec2 originXZ=(vec2(.54*(seed(i+1.)-.5),.32*(seed(i+3.)-.5))+swirl*k)*
                  (1.-.28*gatherSoft.x);
    originXZ.x+=impact.w*impact.z*.88*(1.-.61*q);
    originXZ+=jet*(.16+.86*seed(i+25.))*smoothstep(.0,.42,q);
    vec3 origin=vec3(originXZ.x,travel+.17*air[1].w*q,originXZ.y);
    glow=(1.-smoothstep(.46,1.,q))*smoothstep(0.,.14,q)*
         (1.-smoothstep(.18,.44,seed(i+22.)-.38*blast-.26*fire.z));
    origin.x-=.13*(1.-fuel.x);
    glow*=smoothstep(.0,.32,.11+.23*fuel.x+.36*blast-.28*seed(i+14.)+.25*fuel.z)*(1.-.85*fuel.y);
    float width=.0021+.0046*seed(i+4.);
    origin+=vec3(spot.x*width+spot.y*jet.x*width*1.7,spot.y*width*(1.9+1.1*blast),0.);
    vec3 u=origin-eyePos-vec3(0.,.77,2.24);
    vec3 p=u+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,u)+eyeQuat.w*u);
    float z=-p.z;
    vec2 l=bounds.xz,r=bounds.yw;
    gl_Position=vec4((2.*p.xy-z*(r+l))/(r-l),z-.10,z);
}
)GLSL";
constexpr const char *SPARK_FS=R"GLSL(#version 300 es
precision highp float;
in vec2 spot;
in float glow;
out vec4 C;
void main(){
    float r=dot(spot,spot);
    vec3 col=vec3(1.,.41,.08)*(.7*exp(-13.*r)+.52*exp(-4.*r))*glow;
    C=vec4(displayColor(col),0.);
}
)GLSL";
