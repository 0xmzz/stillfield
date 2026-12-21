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
uniform vec2 bankAngle;
uniform float quench;
uniform vec4 burnSources;
uniform vec4 fireFeet[3];
uniform vec2 coalState;
uniform vec2 gatherSoft;
uniform vec3 eyePos;
uniform float seconds;
uniform highp sampler3D grain;
uniform highp sampler2DArray surfaceTex,hearth;
uniform float rustle;
uniform highp sampler2D lakeTex;
uniform highp sampler2D deepSky,soilMap,soilRelief;
uniform highp sampler2D seaFrame;
uniform vec2 seaScale;
uniform bool swellReady;
uniform bool surveyOn;
uniform vec4 swash;
uniform float skyFootprint;
uniform vec4 weatherMotion;
#ifdef CAMP_MESH
const bool scanned=true;
#else
uniform bool scanned;
#endif
uniform highp sampler2D pitColor,pitDepth;
uniform vec4 pitRect;
uniform highp sampler2DArray rayField;
uniform highp sampler2D emberField;
uniform float bounceGain;
#ifdef CAMP_STEP
uniform highp sampler3D motionAtlas;
uniform vec3 motionFrame[2];
uniform float motionBlend;
#endif
uniform vec4 rayWeights[2];
uniform vec4 lightMix;
uniform vec3 fireCentre;
#if defined(CAMP_STEP) || defined(CAMP_CACHED)
uniform highp sampler3D cloud;
const vec3 origin3=vec3(-.84,.054,-1.06),extent3=vec3(1.68,1.58,1.64);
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
// The far ridge and galaxy turn only with the viewing ray. The drifting
// layers below them sit on curved shells at finite altitude in both eyes.
vec2 sphereUV(vec3 d){
    return vec2(.5+atan(d.x,-d.z)/TAU,.5-asin(clamp(d.y,-1.,1.))/3.14159265);
}
)GLSL"
#include "bank156.glsl.inc"
R"GLSL(
// The Milky Way, moon and stellar points all use the same direction at
// infinity. Translation and IPD must never separate a point from its sky.
vec3 stellarLight(vec3 d,float density){
    if(d.y<=.018)return vec3(0.);
    vec2 samplePos=vec2(512.)+499.2*d.xz*inversesqrt(1.+d.y);
    vec4 peak=texelFetch(weatherMap,ivec3(ivec2(floor(samplePos)),2),0);
    float f=peak.b;
    if(f<.001)return vec3(0.);
    vec2 delta=(peak.rg*255.-128.)*(1./64.)+.5-fract(samplePos);
    // Invert the local Lambert scale. Keep a finite pixel footprint at
    // all quality settings and retain only a small wing on bright cores.
    float yy=1.+d.y;
    float radial=dot(delta,d.xz);
    float r2=yy*dot(delta,delta)+radial*radial*(2.+(1.-d.y)/yy)/yy;
    float width=density*(.250+.030*f);
    float u=r2/(width*width);
    float energy=(1.61*f+.84*f*f)*exp2(-.72135*u);
    energy+=.026*f*f*exp2(-.115*u);
    float blue=(peak.a-.5)*2.;
    vec3 tint=vec3(.90-.30*blue,.928-.085*abs(blue),.97+.39*blue);
    return tint*energy*(1.-smoothstep(.95,1.35,length(delta)));
}
vec3 skyRadiance(vec2 uv,vec3 d){
    vec3 field=textureLod(lakeTex,uv,skyFootprint+.59).rgb;
    vec3 broad=textureLod(lakeTex,uv,4.).rgb;
    float light=dot(broad,vec3(.27,.58,.15));
    float core=smoothstep(.10,.39,light);
    vec3 low=vec3(.018,.028,.064);
    vec3 tint=mix(vec3(.82,1.,1.16),vec3(1.12,1.018,.963),core);
    vec3 dust=low+max(vec3(0.),broad-vec3(.032,.038,.071))*tint*1.17;
    // Keep fine dust structure. Limit baked point residuals, which would
    // otherwise leave a fuzzy second star at the unshifted direction.
    vec3 resolved=field-broad;
    dust+=min(resolved,vec3(.032+.044*core))*mix(1.02,1.33,core);
    float density=exp2(skyFootprint-1.);
    vec3 points=stellarLight(d,density);
    vec3 glow=max(vec3(.009,.014,.028),dust);
    glow-=max(vec3(0.),glow-.57)*.32;
    return glow+points*max(vec3(.18),1.-1.04*glow)*smoothstep(.032,.18,d.y);
}
// A distant, partially lit disc on the same bearing as the cool specular
// lobe on the rock survey. The air scatters the brightest part of the limb.
vec3 moonlitAir(vec3 sky,vec3 d,float density,float cloud){
    vec3 axis=normalize(vec3(.39,.52,-.72));
    vec3 diff=d-axis;
    float q=dot(diff,diff);
    if(q>.118)return sky;
    vec3 silver=vec3(.62,.764,.987);
    float aureole=.095*exp2(-62.*q)+.159*exp2(-1860.*q);
    sky+=silver*aureole*(.79+.86*cloud);
    if(q<.00014){
        vec3 right=normalize(vec3(.72,0.,.39));
        vec2 plane=vec2(dot(diff,right),dot(diff,cross(right,axis)))/.0071;
        float z=sqrt(max(0.,1.-dot(plane,plane)));
        float sun=dot(vec3(plane,z),normalize(vec3(.814,-.47,-.38)));
        float blur=.12*density;
        float lit=smoothstep(-blur,blur,sun);
        vec3 body=vec3(.119,.151,.208)+vec3(.98,.914,.813)*lit*(.9+.20*sun);
        sky=mix(sky,body,1.-smoothstep(1.-blur,1.+blur,length(plane)));
    }
    return sky;
}
// The matte has no depth data. Even a shift confined to its lower half
// bends the tree trunks when walking. Reproject only real foreground meshes.
vec4 coveBackdrop(vec3 d){
    vec2 st=sphereUV(d);
    return textureLod(deepSky,vec2(st.x,st.y*2.-.5),0.);
}
vec3 shoreline(vec3 d,float t){
    float storm=weatherMotion.x;
    float veil=1.-smoothstep(.015,.31,d.y);
    vec4 cove=vec4(0.,0.,0.,1.);
    if(d.y<.687 && (d.y<.21 || d.z>-.58)){
        cove=coveBackdrop(d);
        // Keep the antialiased edge but don't shine stellar cores through
        // narrow branches or a compressed half-covered silhouette.
        cove.a=mix(smoothstep(.22,.96,cove.a),1.,smoothstep(.628,.687,d.y));
        // Keep the side trees. The open channel now looks directly out
        // between the two headlands, without the old town on the horizon.
        if(emberTide>0.){
            float pass=emberTide*smoothstep(.54,.72,-d.z)*smoothstep(-.05,-.012,d.y);
            cove.a=mix(cove.a,1.,pass);
            cove.rgb*=mix(vec3(1.),vec3(.72,1.05,1.14),emberTide);
        }
        if(cove.a<.004)return cove.rgb*(.84-.20*dusk);
    }
    vec2 uv=.5+.4875*d.xz*inversesqrt(1.+max(-.03,d.y));
    vec3 gal=skyRadiance(uv,d);
    gal=mix(min(gal,vec3(.132,.162,.204)),gal,smoothstep(.84,.99,cove.a));
    float path=.42/(d.y+sqrt(d.y*d.y+.052));
    vec2 plane=d.xz*path;
    vec2 low=plane*(1.-eyePos.y/186.)+eyePos.xz*.00114;
    vec2 advection=weatherMotion.yz;
    vec4 bank=textureLod(weatherMap,vec3(low+vec2(.64,.42)-advection,0.),.26+veil*1.14);
    vec2 high=mat2(.31,-.48,.67,.23)*plane+vec2(.44,.16)-weatherMotion.yz*.43;
    vec2 vapour=textureLod(weatherMap,vec3(high,0.),.84+veil).ba;
    // Thin drifting haze modulates transmission instead of blinking points.
    gal*=1.-.085*bank.b;
    float depth=smoothstep(.031,.48,d.y);
    float opacity=mix(.30,.55,storm)*(1.-.86*depth);
    float wisps=(.086+.079*storm)*vapour.x;
    float cover=opacity*bank.b+wisps*(1.-bank.b);
    vec3 daylight=mix(vec3(.112,.118,.145),vec3(.043,.061,.099),depth);
    vec3 sky=mix(gal*1.13,daylight,.72*veil);
    sky=polarVeil(sky,d,.14);
    sky=moonlitAir(sky,d,exp2(skyFootprint-1.),bank.b);
    sky=mix(sky,vec3(.033,.043,.071),cover)+
        vec3(.128,.152,.206)*(bank.a*opacity+vapour.y*.077*(1.-bank.b));
    // Place the rain behind the photographed headlands and in front of stars.
    sky=offshoreSky(sky,d,bank.rg-.5,.18,surveyOn,eyePos+seat);
    return mix(cove.rgb*.84,sky,cove.a)*(.98-.217*dusk);
}
vec3 valley(vec3 d,float t){
    if(scanned)return shoreline(d,t);
    float az=atan(d.x,-d.z),el=asin(clamp(d.y,-1.,1.));
    float e=el-.026;
    float u=.5+.5*d.x*inversesqrt(max(.00001,dot(d.xz,d.xz)));
    float v=.554-e*1.28;
    if(v>.56)v+=.0018*(noise(vec3(az*24.,e*313.-.42*t,0.))-.5);
    vec3 plate=textureLod(lakeTex,vec2(u,clamp(v,.001,.999)),0.).rgb;
    // A single celestial sphere at infinity. Keep the low alpine ridge.
    float top=smoothstep(.15,.365,e);
    vec3 nightSky=mix(vec3(.026,.043,.10),vec3(.001,.004,.014),smoothstep(.15,1.,el));
    vec3 stars=vec3(0.);
    if(top>0.){
        vec2 st=vec2(.5+az/TAU,.5-el/3.14159265);
        stars=textureLod(deepSky,vec2(st.x,st.y*2.-.5),.22).rgb;
    }
    vec3 col=mix(plate*vec3(.63,.71,.87),nightSky,top);
    col+=stars*top*(.53+.66*dusk);
    col*=1.-.56*smoothstep(-.04,.21,-e);
    // The distant lake catches a restrained, broken reflection from the
    // hearth. It follows the water texture rather than painting a flat bar
    // across the horizon, so the real landscape remains the main signal.
    if(v>.55&&v<.99&&abs(az)<.43){
    float waterMask=smoothstep(.55,.68,v)*(1.-smoothstep(.86,.99,v))*(1.-smoothstep(.025,.43,abs(az)));
    float fireGlow=clamp(.24*heat+.18*catchLight+.16*bed+.30*rekindle,0.,1.);
    float ripple=0.5+0.5*sin(az*38.+t*.21+1.6*sin(az*8.-t*.047)+e*57.);
    ripple=0.56*ripple+0.44*(0.5+0.5*sin(az*91.-t*.37+e*131.));
    col+=vec3(1.,.238,.052)*waterMask*fireGlow*(.009+.022*ripple)*
         (0.72+0.28*smoothstep(.55,.78,v));
    }
    return col*(1.-.77*dusk);
}
vec3 dirt(vec3 p,float lit,float depth,float wetFilm){
    float r=length(p.xz);
    // At a shallow angle the footprint gets long along the view ray.
    // Keep detail across it, but band-limit displacement before parallax.
    float lod=clamp(log2(.765*depth*max(1.,depth*.48)),.08,4.);
    vec2 st=p.xz*mat2(.31,-.137,.137,.31)+vec2(.73,.18);
    // Relief stays in world space. Project a short distance into the gravel
    // and sample the displaced normal and AO at the new point.
    vec3 toEye=eyePos+seat-p;
    vec2 parallax=(toEye.xz*mat2(.31,-.137,.137,.31))*.083/max(toEye.y,.46);
    float h=textureLod(soilRelief,st,lod+.32).b;
    // White is high in this survey. The top of a stone intersects the
    // eye ray closer to the viewer than the flat ground under it.
    st+=parallax*(h-.388);
    vec4 detail=textureLod(soilRelief,st,lod);
    vec3 base=textureLod(soilMap,st,lod).rgb;
    vec2 slope=mat2(.915,-.404,.404,.915)*(detail.rg-.5)*2.12;
    vec3 N=normalize(vec3(slope.x,.89,slope.y));
    vec3 L=fireCentre-p;
    float shadow=0.;
    if(lightMix.x<1. || r>1.70)
        shadow=textureLod(soilMap,clamp(.5+p.xz/3.2,.001,.999),.83).a;
    float indirect=0.,openSky=1.,coal=0.;
    if(lightMix.y>0. && r<2.){
        vec2 stGround=clamp(.5+p.xz*.25,vec2(.002),vec2(.998));
        stGround.y*=.5;
        float boundary=1.-smoothstep(1.70,2.,r);
        if(lightMix.x>0.){
            vec4 low=textureLod(rayField,vec3(stGround,0.),0.);
            vec4 high=textureLod(rayField,vec3(stGround,1.),0.);
            float v=dot(low,rayWeights[0])+dot(high,rayWeights[1]);
            shadow=mix(shadow,v,lightMix.x*boundary);
        }
        // Distant soil receives negligible return from the pit. Avoid
        // three texture reads per pixel beyond the contact region.
        if(r<1.38){
            float nearPit=1.-smoothstep(1.12,1.38,r);
            vec4 a=textureLod(rayField,vec3(stGround,2.),0.);
            vec4 b=textureLod(rayField,vec3(stGround,3.),0.);
            vec4 exposure=textureLod(rayField,vec3(stGround,4.),0.);
            indirect=nearPit*(dot(a*a,rayWeights[0])+dot(b*b,rayWeights[1]));
            openSky=mix(1.,(.13+.87*exposure.r)*(.24+.76*exposure.g),nearPit);
            coal=nearPit*exposure.b*exposure.b;
        }
    }
    float lambert=max(0.,dot(N,normalize(L)));
    float power=lit*(1.-.82*lightMix.w)+lightMix.z;
    float intensity=power*2.78/(1.+.39*lightMix.z);
    float att=shadow*intensity/(1.+3.7*dot(L,L));
    float lunar=max(0.,dot(N,normalize(vec3(.39,.52,-.72))));
    float lip=smoothstep(.327,.455,detail.b);
    vec3 sky=vec3(.163,.221,.324)*(.30+.43*N.y+(.52+.29*lip)*lunar)*(1.-.26*dusk)*openSky;
    vec3 lamp=vec3(1.,.588,.291)*(.108+1.44*lambert)*att*(.88+.34*lip);
    lamp+=vec3(1.,.442,.159)*indirect*intensity*3.48;
    lamp+=vec3(1.,.297,.067)*coal*(.56+bed+heat);
    if(bounceGain>0. && r<1.28){
        float spill=textureLod(emberField,.5+p.xz/2.56,0.).r;
        // Shallow rays reach inside the pit and find gaps between rocks.
        lamp+=bounceGain*spill*vec3(2.85,.78,.186)*(.53+.84*lambert)*(1.-.28*lightMix.y);
    }
    float ao=.295+.94*detail.a*detail.a;
    vec3 gravel=base*ao*(sky+lamp*(.97-.19*smoothstep(.94,2.4,r)))*(.42+.58*smoothstep(.78,.97,r));
    if(wetFilm>.02 && att>.002){
        vec3 view=normalize(eyePos+seat-p);
        vec3 halfV=normalize(view+normalize(L));
        float facet=pow(max(0.,dot(N,halfV)),55.);
        gravel+=vec3(1.,.61,.28)*wetFilm*facet*att*(.38+.82*detail.a);
    }
    return gravel;
}
// A gently sloping spit of gravel reaches back into the photographed
// wooded bank. Air, sea, wet sand and the grain of the beach share metres.
float strand(vec2 xz){
    vec2 q=vec2(.79*xz.x-.145*xz.y,min(.0,xz.y-.39));
    return length(q)-2.91+.204*sin(1.71*xz.x+.73*xz.y)+.118*sin(2.61*xz.y-3.13*xz.x);
}
vec4 shoreSurface(vec3 o,vec3 d,float lit){
    // True displaced geometry and depth testing replace the flat water
    // intersection. Only evaluate the gravel under the wet fringe.
    if(d.y>(surveyOn?.47:.043))return vec4(0.,0.,0.,1.);
    // Clamp to the centres of the last written texels at reduced resolution.
    vec2 inset=.5/vec2(textureSize(seaFrame,0));
    vec2 seaUV=clamp(uv*seaScale,inset,seaScale-inset);
    vec4 water=swellReady?textureLod(seaFrame,seaUV,0.):vec4(0.);
    if(d.y>.043&&water.a<.0001)return vec4(0.,0.,0.,1.);
    // The dry front, open water and rain above it do not need a side
    // panorama mask. Fully covered pixels never need a floor intersection.
    if(d.z<-.58 && (water.a>.998 || d.y>.043))
        return vec4(water.rgb*(1.-.22*dusk),1.-water.a);
    float inland=smoothstep(.12,.75,d.z);
    float plane=max(.025,o.y)/max(.0001,-d.y);
    // Wide crossfades let photographed water show through real crests.
    // Keep a narrow, irregular boundary at the foot of the distant bank.
    float trail=0.;
    if(inland>.001){
        // Keep the dry edge fixed in metres as the viewer changes seat.
        vec2 behind=o.xz+d.xz*plane;
        float border=behind.y+.37*sin(behind.x*2.15)+.115*sin(behind.x*6.49);
        trail=inland*smoothstep(5.55,7.78,border);
    }
    // Keep the photographed tree roots and branches in the coves.
    float photo=max(smoothstep(.825,.982,d.x)*(1.-smoothstep(.06,.31,-d.y)),
                    smoothstep(.83,.988,-d.x)*(1.-smoothstep(.06,.19,-d.y)));
    if(photo>.001 && d.x>.81){
        float trunk=coveBackdrop(d).g;
        photo*=.11+.89*(1.-smoothstep(.047,.108,trunk));
    }
    float cover=max(trail,photo*smoothstep(4.2,6.0,plane));
    cover*=1.-smoothstep(.98,1.,water.a)*(1.-smoothstep(3.9,4.4,plane));
    water.rgb*=1.-.22*dusk;
    if(water.a>.998&&cover<.001)return vec4(water.rgb,0.);
    if(cover>=.999)return vec4(0.,0.,0.,1.);
    // Accumulate the uncovered background weight here so sky and
    // atmospheric scattering have one shader call site for the whole bay.
    float uncovered=1.-water.a;
    vec3 land=vec3(0.);
    if(uncovered>.001 && plane<12.5 && d.y<=-.002){
        vec3 p=o+d*plane;
        float edge=strand(p.xz);
        if(edge<1.4){
            float film=smoothstep(swash.z-.28,swash.z+.11,edge);
            float wet=max(.39*smoothstep(-1.28,.25,edge),film);
            // An oblique view from behind the fire can see past the old
            // 8.5 m ground cutoff. Finish blending before the mesh limit.
            float beach=uncovered*(1.-smoothstep(.58,1.4,edge))*(1.-smoothstep(8.,12.5,plane));
            land=(dirt(p,lit,plane,film)*(1.-.52*wet)+vec3(.011,.018,.028)*wet)*beach;
            if(emberTide>0.)land+=beach*wet*film*vec3(.002,.106,.111)*
                (.19+.81*swash.y)*emberTide;
            uncovered-=beach;
        }
    }
    return vec4((water.rgb+land)*(1.-cover),mix(uncovered,1.,cover));
}
vec3 coast(vec3 o,vec3 d,float lit,float t){
    vec4 result=shoreSurface(o,d,lit);
    if(result.a>.001)result.rgb+=result.a*shoreline(d,t);
    return result.rgb;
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
    float emberLight=(1.-.14*gatherSoft.y)*(1.+.066*coalState.y);
    // The impact warms only the patch under the puff and leaves a short
    // decaying wake. The patch stops following the head after the puff.
    vec3 coalSource=vec3(.79*impact.w,.099,.156+.068*impact.z);
    vec3 gap=p-coalSource;
    float bell=1./(1.+dot(gap,gap)*15.);
    float fan=impact.z*bell*(1.-.68*dusk)*(1.+.21*quench);
    emberLight*=1.+.44*fan;
    if(kind==0.){
        if(r>1.17){
            vec4 field=scan(p.xz*.696,2.,lod-.14);
            float shadeG=(.052+.88*field.r*field.r)*(.46+1.5*field.a);
            return shadeG*(sky*.46+lamp*(.13+.58*field.g));
        }
        float dirt=noise(p*5.7);
        vec4 gritA=scan(p.xz*.696,2.,lod-.14);
        vec4 gritB=vec4(.45,.5,.5,0.);
        if(r<.66)gritB=tile(p.xz*1.56,2.,lod+.11);
        n=normalize(n+vec3(gritA.g-.54,0.,gritA.b-.45)*2.13);
        albedo=(.063+.86*gritA.r*gritA.r)*(.53+.7*dirt)*(.53+1.32*gritA.a);
        float micro=0.5+0.5*noise(p*31.0+vec3(.0,t*.006,0.));
        albedo*=.88+.20*micro;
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
        // A rough mineral highlight breaks up the old plastic-looking
        // pinpoint and keeps the stones matte away from the hearth.
        float spec=max(.0,dot(n,normalize(normalize(l)-ray)));
        vec3 reflection=vec3(1.,.61,.26)*
            (pow(spec,15.)*.105+pow(spec,4.)*.018);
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
        float emberMode=smoothstep(.19,.86,coalState.x+.31*rekindle);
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
            // Heat is retained along split grain and below the char crust.
            float shelter=.41+.28*hotSide+.18*emberFacing+.28*open+.21*fissure;
            float fluxHeat=mix(mix(activeHeat,coal*shelter,emberMode),vein,quench);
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
    vec4 pockets;
};
Plume plume(){
    Plume s;
    float localHeat=dot(burnSources,vec4(.25));
    s.spread=clamp(bed+.17*growth+.23*heat+.18*catchLight+.11*localHeat,0.,1.);
    // The four combustion lobes are kept as separate ignition pockets. Their
    // small bias keeps a quiet bed alive while preserving uneven real fire.
    s.pockets=clamp(burnSources*1.38+vec4(.14,.08,.12,.06)+
                    vec4(.12*rekindle,.06*heat,.08*catchLight,.04*growth),0.,1.);
    s.base=air[0].xy;s.stream=air[0].zw;s.tip=air[1].xy;
    s.force=min(1.,1.11*length(mix(s.base,s.stream,.54)));s.gather=gatherSoft.x;
    float burning=.447+.40*s.spread+.037*growth+.104*catchLight*(1.-quench);
    // A side hit leaves the far side standing. A central jet flattens
    // the front and splits around the wood.
    float sideHit=min(1.,abs(impact.x)*3.23);
    float bend=1.-(.55-.35*sideHit)*s.force+.10*air[1].z+.065*s.gather;
    s.h=burning*bend*(1.-.81*quench)*(1.-.90*coalState.x)*
        (.946+.101*localHeat)*(1.-.19*s.force)+.065*rekindle;
    s.shift=vec2(-.112,.141)*(1.-s.spread);
    // A surviving tongue starts near the hot patch then spreads to the
    // other splits as the fuel front is re-established.
    s.shift+=vec2(bankAngle.y,-bankAngle.x)*(.56*impact.w*impact.z*quench);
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
    vec2 tangent=vec2(bankAngle.y,-bankAngle.x);
    float dx=dot(p.xz-.33*lift0*stream,tangent)-impact.x;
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
    float exposed=clamp(.88+.68*dot(q,bankAngle)+.53*dot(q,tangent)*dot(jet,tangent),.5,1.22);
    q-=(.115*base*lo+.227*stream*lo+.442*tip*hi)*exposed*contact*vec2(1.33,1.);
    // The fastest part of the jet is transparent. Heated gas curls up
    // from both sides of the channel as it reaches the back of the pit.
    q-=tangent*(clamp(dx*8.,-1.,1.)*.13*localForce*lo);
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
    float split=dot(q-impact.x*tangent-.01*bankAngle,side);
    q-=side*(.138*clamp(split*12.,-1.,1.)+.094*cell.x)*lo;
    // Voice energy only agitates the thin upper sheet. It cannot change
    // fuel, heat, the core velocity, or the detector.
    float flutter=rustle*lo*(.045*sin(t*19.+y*4.)+.086*ripple.g);
    vec2 w=q+drift.xz*.78+.078*ripple.xz;
    w+=side*(.18*ripple.y+.24*cell.w)*lo+vec2(flutter,flutter*.29);
    vec4 curls=flux((f+.12*cell.rgb+.062*ripple.rgb)*vec3(27.,13.,25.)-vec3(0.,10.8,0.)*t)-.5;
    float detail=curls.x;
    float turbulent=.63*cell.w+.39*ripple.y+.19*detail;
    // Shear rolls in opposite directions on either side of the hot core.
    float swirl=sin(7.5*y-5.3*t+cell.w*4.2);
    w+=vec2(-w.y,w.x)*(.32*swirl+.52*cell.x)*lo;
    float buoy=y+turbulent+flare+.125*swirl*lo;
    float foot=1.-.21*smoothstep(.16,1.1,y);
    vec2 p1=w-vec2(-.221,.086)*foot,p2=w-vec2(.237,-.064)*foot;
    vec2 p3=w-vec2(.078,.173)*foot,p4=w-vec2(-.123,-.195)*foot;
    // Thin folds follow the long axis of each split. They lose material
    // at different rates as they rise, curl, and pinch off.
    // Each plume consumes gas from the log sections immediately below it.
    // Let each pocket shed gas at its own rate. Wrinkles travel up the
    // flame, so tips tear away instead of the whole fire pulsing in sync.
    float age=t-.56*p.y;
    vec4 flick=vec4(cell.w,ripple.z,cell.x,ripple.y);
    vec4 delta=clamp(burnSources-.44,-.44,.50)*(.052+.014*lo)
        +(.012+.024*lo)*flick;
    delta-=lo*vec4(.043,.045,.055,.021)*(.55+.45*sin(
        vec4(3.21,4.76,2.38,3.8)*age+vec4(.31,4.81,1.24,2.55)+2.8*flick));
    float outer=max(delta.x+.114-length(vec2(p1.x+.5*p1.y,1.48*p1.y))+.09*cell.y-.26*(1.-L)-.166*buoy,
                    delta.y+.118-length(vec2(1.38*p2.x-.42*p2.y,p2.y))-.082*ripple.x-.26*(1.-R)-.173*buoy);
    float inner=max(delta.z+.088-length(vec2(p3.x,1.74*p3.y+.48*p3.x))-.063*cell.x-.22*(1.-F)-.165*buoy,
                    delta.w+.116-length(vec2(.84*p4.x,1.48*p4.y-.4*p4.x))+.07*cell.w-.19*(1.-B)-.138*buoy);
    // Four offset roots prevent the lower flame from becoming one sheet.
    // They fade independently as the local gas pockets are consumed.
    // Each pocket sits on the same axis as its underlying thermal lobe.
    // Avoid a uniform hot column as neighbouring plumes meet at the top.
    vec4 affinity=exp2(-64.*vec4(dot(p1,p1),dot(p2,p2),dot(p3,p3),dot(p4,p4)));
    float sourceHeat=min(1.,dot(s.pockets,affinity));
    float root=.079+.017*spread+.024*sourceHeat*(1.-localForce)-.137*buoy-
               length(vec2(w.x+.34*w.y,1.16*w.y));
    float core=max(max(inner,outer),root)+.059*detail+.053*cell.r+.029*curls.g;
    float filament=.5+.5*sin(18.*w.x+7.*w.y+t*3.1+4.*ripple.g);
    core+=.018*(filament-.5)*(1.-.46*quench);
    float veil=(1.-smoothstep(.82,1.26,y))*(1.-smoothstep(.69,1.31,buoy))*(1.-.85*coalState.x*coalState.x);
    veil*=1.-smoothstep(.107,.225,r2);
    vec2 rim=abs(p.xz-mid.xz)/space;
    veil*=1.-smoothstep(.82,1.,max(rim.x,rim.y));
    float edge=1.-smoothstep(.002,.023,abs(core-.003));
    float sheath=smoothstep(-.013,.018,core);
    float wick=smoothstep(.084,.202,p.y);
    // Fuel is supplied unevenly by the splits, with a slow wandering
    // ignition front. Filaments detach above the hotter pockets.
    float pocket=.41+.59*(.5+.5*sin(14.*p.x+8.*p.z+1.82*t+6.*cell.w));
    // Keep dark channels between roots and let each source shed its own
    // filaments. This is cheaper than an additional volume lookup.
    float pocketGain=mix(.915,1.21,sourceHeat);
    float density=(.079*sheath+1.33*edge)*veil*wick*mix(pocket,.94,lo)*
        pocketGain*(.88+.24*filament)*(1.-(.72-.57*off)*localForce*lo);
    // The stream strips reacting gas from exposed wood. Low, sheltered
    // pockets can continue to burn under the crossed logs.
    density*=1.-quench*(.59+.27*fan+.13*lo);
    float temp=clamp(.289+core*3.18+.582*(1.-buoy)+.166*edge+
                     .23*detail+.12*sourceHeat+.085*heat,.045,1.49);
#ifdef CAMP_STEP
    // Sample the volume in the local, bent frame of the incoming jet.
    // This modulates the source term. Transport and the old, displaced gas
    // remain live even when the underlying 200-frame simulation wraps.
    if(motionBlend>=0.){
        float yaw=.31*sin(.82*t)+.18*s.stream.x+.08*sin(.373*t);
        vec2 body=mat2(1.,yaw,-yaw,1.)*(q+.21*drift.xz+.025*ripple.xz);
        vec3 tc=vec3(.50+body.x*1.04,.49+body.y*1.03,.102+.70*y+.017*cell.y);
        tc=clamp(tc,vec3(.011),vec3(.989))*vec3(.2,.2,.125);
        float a=textureLod(motionAtlas,motionFrame[0]+tc,0.).r;
        float b=textureLod(motionAtlas,motionFrame[1]+tc,0.).r;
        float sheet=mix(a,b,motionBlend);
        float aperture=smoothstep(.03,.25,s.spread)*(.57+.43*sourceHeat);
        float shell=sheet*(.53+1.42*sheet);
        float contactGas=veil*wick*aperture*(1.-quench*(.63+.26*fan+.10*lo));
        float tongues=contactGas*shell*(1.22-.50*localForce*lo);
        float reactive=mix(mix(.44,.30,lo),.97,smoothstep(.04,.44,force))*density;
        float hotGas=clamp(.42+.88*sheet-.21*y+.14*detail+.082*heat,.12,1.44);
        temp=mix(temp,hotGas,tongues/max(.015,reactive+tongues));
        density=reactive+max(0.,tongues);
    }
#endif
    // Both the seed and the widening gases use the section that is actually
    // releasing fuel. A cold log cannot make a flame because the bed is hot.
    float supply=max(max(burnSources.x,burnSources.y),max(burnSources.z,burnSources.w));
    float burn=max(max(fireFeet[0].w,fireFeet[1].w),fireFeet[2].w);
    // Do not fill the entire stack with the first tiny flame. Broaden
    // only as neighbouring pockets of gas join, or as the gas rises.
    float crossWind=p.x-.33*jet.x*lo;
    float lane=mix(fireFeet[0].w,fireFeet[1].w,smoothstep(-.23,-.025,crossWind));
    lane=mix(lane,fireFeet[2].w,smoothstep(0.,.177,crossWind));
    float feed=smoothstep(.006,.44,max(supply,.73*burn))*
               mix(.22+.30*lo,1.,smoothstep(.032,.39,lane+.18*sourceHeat));
    density*=feed;
    // Close to the timber, inject three short, independently flickering
    // reaction fronts. The volume carries them up between the taller sheets.
    if(p.y<.51 && abs(p.z-.214)<.21 && abs(p.x)<.45 && burn>.001){
        float anchor=0.;
        for(int j=0;j<3;j++){
            vec3 diff=p-fireFeet[j].xyz;
            float rise=clamp(diff.y/.265,0.,1.);
            vec2 v=diff.xz-(.78*stream+cell.xz*.55)*max(diff.y,0.)-.029*ripple.xz;
            float sidewall=dot(v*vec2(10.4,21.),v*vec2(10.4,21.));
            float leak=smoothstep(-.032,.012,diff.y)*(1.-smoothstep(.20,1.,rise));
            float lip=clamp(1.13-sidewall+.65*detail-.46*rise,0.,1.);
            float seatGas=fireFeet[j].w*leak;
            anchor+=seatGas*lip;
        }
        float rootGas=anchor*(1.-quench)*(.81+.59*ripple.y+.42*detail);
        density+=rootGas;
        temp=mix(temp,.95+.24*detail,clamp(1.8*rootGas,0.,1.));
    }
    float soot=smoothstep(.51,1.02,p.y)*(1.-smoothstep(1.05,1.7,p.y))*
        (1.-smoothstep(.02,.35,length(w))) * max(0.,.34+1.27*cell.w+.74*ripple.y);
    // Turbulence carries heat up and around the individual burning splits.
    vec2 flow=jet*(1.27+.54*lo)+side*clamp(split*5.,-.76,.76)*lo+.73*cell.xz+.39*ripple.xz-.64*q;
    // Two counter-rotating shear layers on the sides of the mouth jet.
    // Push gas around the wood, lifting it again as it clears the impact.
    float shear=localForce*lo*(1.-hi);
    flow+=side*(split*3.2+.49*ripple.y)*shear;
    float updraft=.45+.84*temp+.53*cell.y+.28*air[1].z;
    updraft+=shear*(.43*smoothstep(.04,.18,abs(split))-.26*fan);
    flow+=vec2(-w.y,w.x)*lo*(2.15*swirl+1.6*ripple.z);
    velocity=vec3(flow.x,updraft,flow.y);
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
            float memory=exp(-timeStep*(mix(46.,9.5,age)+45.*quench));
            float old=incoming.x*memory;
            float fresh=next.x*(1.-memory);
            float mass=old+fresh;
            float temperature=(old*incoming.y+fresh*next.y)/max(.002,mass);
            next.x=max(.985*mass,next.x*(.81-.44*age));
            next.y=mix(next.y,temperature,clamp(old/max(.03,mass),0.,1.));
            next.z=mix(next.z,incoming.z,memory*.81);
            next.w=mix(next.w,incoming.w,exp(-timeStep*(8.6+21.*quench)));
        }
    }
    imageStore(evolved,cell,next);
}
#else
#ifdef CAMP_CACHED
// Sample distinct regions of the isolated real flame. The wood, the shadow
// cache and each eye's first opaque hit use the same metre-scale coordinates.
// Each bank begins inside the split and is swept away from its own root.
// Angled sheets change depth along X and rise in Z as the jet travels.
uniform highp sampler2DArray flameFilm,plumeFilm;
uniform vec4 slices[3],rootSize[3];
uniform vec3 columnLean;
vec2 exposure(highp sampler2DArray film,vec2 uv,vec3 pair,float gain){
    // At a splice the next frame is from a matched segment, so the recorded
    // vector to the adjacent source frame cannot be used across that boundary.
    vec2 motion=(textureLod(film,vec3(uv,pair.x),0.).ba*255.-128.)*gain;
    vec2 a=textureLod(film,vec3(uv-motion*pair.z,pair.x),0.).rg;
    vec2 b=textureLod(film,vec3(uv+motion*(1.-pair.z),pair.y),0.).rg;
    return mix(a,b,pair.z);
}
vec3 fireLayer(vec3 ro,vec3 rd,float hit,int i,vec3 root,vec2 band,float yaw){
    vec4 clip=slices[i],size=rootSize[i];
    if(clip.w<.004)return vec3(0.);
    vec3 rel=ro-root;
    // Each eye sees the same curled fire surfaces. Swivel the group about
    // its actual roots, then project the world-space wind into that basis.
    mat2 plane=mat2(bankAngle.y,bankAngle.x,-bankAngle.x,bankAngle.y);
    rel.xz=plane*rel.xz;
    rd.xz=plane*rd.xz;
    vec2 flow=mix(air[0].zw,air[1].xy,.49)*size.z*vec2(1.81,1.);
    vec2 draught=plane*vec2(columnLean[i],0.);
    flow=plane*flow+draught;
    // The plane normal includes the wind-lift slope. Evaluate an additional
    // curved displacement (bow and fluting) in log space, never screen space.
    vec3 normal=vec3(-yaw,yaw*flow.x-flow.y,1.);
    float inv=1./min(-.24,dot(rd,normal));
    float z=-dot(rel,normal)*inv;
    vec3 q=rel+rd*z;
    float x=q.x-flow.x*q.y;
    if(abs(x)>size.x*1.14||q.y<-.105||q.y>size.y+.113)return vec3(0.);
    float bow=min(.076,x*x*1.35)+.026*sin(14.*x+7.*q.y+float(i))*smoothstep(0.,.20,q.y);
    z+=inv*bow;
    if(z<0.||z>hit)return vec3(0.);
    q=rel+rd*z;
    float h=(q.y-.08*q.x)/max(.002,size.y);
    if(h<=0.||h>=1.)return vec3(0.);
    vec3 eddy=flux(q*vec3(7.,4.6,9.)+vec3(2.*float(i),-1.42*seconds,.27*seconds)).xyz-.5;
    float sweep=1.99*(plane*mix(air[0].xy,air[1].xy,smoothstep(.03,.61,h))).x*size.z;
    bool routed=size.w>1.5;
    // The bottom of a flame grips the split. Older hot gas climbs through
    // the shear layer and can coil sideways or separate above the root.
    float lift=smoothstep(.03,.81,h);
    float bend=smoothstep(.03,.46,h);
    x=(q.x-q.y*(sweep+draught.x*(.27+.73*bend)+.118*eddy.x)
       -(.005+.079*lift)*eddy.z)/size.x;
    float cut=1.-smoothstep(routed?.405:.335,.50,abs(x));
    if(cut<=0.)return vec3(0.);
    float climb=h*(1.+.085*eddy.y)+.018*lift*eddy.x;
    vec2 uv0=vec2(routed?.5+(i==2?-x:x):band.x+x*band.y,climb+(routed?.122:0.));
    // Keep tips tapered if an advected sample crosses the film boundary.
    float edge=1.-smoothstep(.895,.995,uv0.y);
    if(edge<=0.)return vec3(0.);
    vec2 filmed;
    if(routed)filmed=exposure(plumeFilm,uv0,clip.xyz,clip.y==clip.x+1.?1./960.:0.);
    else filmed=exposure(flameFilm,uv0,clip.xyz,1./1280.);
    float red=filmed.x, gold=min(red,filmed.y);
    float weight=clip.w*cut*(1.-.68*smoothstep(.03,.38,quench)*h)*(1.-.65*smoothstep(.68,.99,h));
    // At the foot our split wood supplies the light. Do not reproduce
    // fine static outlines of twigs from the camera plate on the new logs.
    if(routed)weight*=mix(.33,1.,smoothstep(.008,.17,h));
    weight*=smoothstep(.0,.053,h+.024*eddy.x);
    // White heat is confined to the brightest overlap. Thin edges remain
    // amber and optically thin, particularly at the tips.
    float core=gold*gold;
    float foot=(1.-smoothstep(.018,.142,h))*smoothstep(.16,.71,red);
    vec3 radiance=vec3(red*red*(2.92+1.35*gold),core*4.06+.21*red*red,
                       core*(.46+1.69*core)+.11*red*gold);
    // A small attached cuff rises from the fissure before it joins the
    // long tongues above. Its perimeter wavers with the same local flow.
    float throat=max(0.,1.-abs(x+.08*eddy.y)*6.8-h*(5.2+1.37*eddy.z));
    float cuff=throat*throat*smoothstep(.0,.022,h);
    return weight*edge*(radiance+vec3(.012,.061,.163)*foot)
         +clip.w*cuff*vec3(2.37,1.04,.36);
}
vec3 tongues(vec3 ro,vec3 rd,float hit){
    vec3 f=fireLayer(ro,rd,hit,0,fireFeet[0].xyz,vec2(.222,.39),-.38);
    f+=fireLayer(ro,rd,hit,1,fireFeet[1].xyz,vec2(.496,.57),.23);
    f+=fireLayer(ro,rd,hit,2,fireFeet[2].xyz,vec2(.798,.398),-.44);
    return f;
}
#endif
vec3 flame(vec3 ro,vec3 rd,vec3 bg,float hit,float t){
    // The volume is sampled as translucent reaction sheets.  A low-frequency
    // fold keeps each tongue readable while a second, stable detail field
    // opens small gaps so the fire does not collapse into one orange wall.
    Plume s=plume();
    vec3 inv=mix(vec3(-1.),vec3(1.),step(vec3(0.),rd))/max(abs(rd),vec3(.00001));
    vec3 a=(s.mid-ro)*inv,span=abs(inv)*s.box;
    vec3 near=a-span,far=a+span;
    float start=max(.0,max(near.x,max(near.y,near.z)));
    float finish=min(hit,min(far.x,min(far.y,far.z)));
    if(start>=finish)return bg;
#ifdef CAMP_CACHED
    // Very short rays end on log faces. Bound work by the actual gas
    // path while keeping the full grid and both eyes at native resolution.
    float intervals=rootSize[0].w>.5 ? clamp((finish-start)*16.5,4.,14.) :
                                      clamp((finish-start)*27.,7.,23.);
#ifdef CAMP_LOW
    intervals=clamp(intervals*.8,4.,14.);
#endif
    int steps=int(ceil(intervals));
#elif defined(CAMP_LOW)
    const int steps=19;
#else
    const int steps=36;
#endif
    float minY=ro.y+min(start*rd.y,finish*rd.y);
    float bound=mix(s.space.x,.285+.51*abs(s.tip.x),smoothstep(.59,1.16,(minY-.136)/max(.02,s.h)));
    if(abs(ro.x-s.mid.x+(start+finish)*.5*rd.x) > bound+.5*(finish-start)*abs(rd.x))return bg;
    float midRay=(start+finish)*.5;
    float liftAt=smoothstep(.03,1.04,(minY-.136)/max(.02,s.h));
    vec2 spread=vec2(.274+.178*s.spread,.261+.165*s.spread);
    vec2 dist=abs(ro.xz+midRay*rd.xz-s.shift-(.28*s.stream+.40*s.tip)*liftAt);
    if(any(greaterThan(dist,spread+(.5*(finish-start))*abs(rd.xz)+.19*abs(s.tip))))return bg;
#ifdef CAMP_CACHED
    // A fractional last sample avoids a whole-ray phase jump at each
    // transition in step count as the viewer moves across the logs.
    float st=(finish-start)/intervals;
#else
    float st=(finish-start)/float(steps);
#endif
    mediump vec3 color=vec3(0.);
    mediump float tr=1.,fume=0.;
    vec3 p=ro+rd*(start+.49*st);
    for(int i=0;i<steps;i++,p+=rd*st){
        float segment=st;
#ifdef CAMP_CACHED
        segment=st*min(1.,intervals-float(i));
        p-=rd*(.49*(st-segment));
        // Skew the detail field away from the voxel axes to keep rolling
        // gas from revealing the horizontal lattice, especially up close.
        vec3 q=p*vec3(29.6,10.6,23.2);
        mediump vec4 eddy=flux(q+q.yzx*vec3(.27,.31,-.23)-vec3(2.66,9.3,-.24)*t)-.5;
        float lift=smoothstep(.15,.83,p.y);
        vec3 swept=p+eddy.xyz*(.018+.055*lift);
        mediump vec4 hot=textureLod(cloud,(swept-origin3)/extent3,0.);
        // Sharper, stretched burning fronts. Broken translucent pockets
        // reveal darker timber behind them rather than an even orange veil.
        mediump float edge=hot.x-.175-.083*lift+.218*eddy.w;
        mediump float density=max(0.,edge)*(2.06+1.92*eddy.w);
        hot.y+=.26*eddy.y+.038*lift+.082*hot.w;
#else
        vec3 velocity;
        vec4 hot=emitter(s,p,t,velocity);
        float density=hot.x;
#endif
        // Break the reaction sheet into connected ribbons.  The fields vary
        // gently in time so the flame folds naturally without strobing.
#ifdef CAMP_CACHED
        mediump vec4 fold=eddy;
#else
        vec4 fold=flux(p*vec3(23.,14.,21.)-vec3(.19,5.7,-.31)*t)-.5;
#endif
        mediump float ribbon=smoothstep(-.18,.26,fold.x+.42*fold.w+.17*fold.y);
        mediump float holes=smoothstep(-.24,.22,fold.z+.34*fold.y);
        density*=mix(.28,1.29,ribbon)*mix(.51,1.21,holes);
        float tear=smoothstep(.28,.92,p.y);
        vec2 uvw=abs((p.xz-s.mid.xz)/s.space);
        density*=1.-smoothstep(.79,.99,max(uvw.x,uvw.y));
        density*=1.-.41*tear*(1.-ribbon);
        density*=1.-min(.59,s.force*1.14)*smoothstep(.38,.72,p.y);
        mediump float temp=clamp(hot.y*1.65,0.,1.42);
        mediump float core=temp*temp;
        mediump vec3 emission=vec3(3.62,.415,.037)*temp+vec3(.25,1.54,.56)*core*core;
        emission+=vec3(.048,.107,.414)*(1.-smoothstep(.132,.274,p.y))*(1.-min(1.,temp));
        // Let hot soot build toward the tip while preserving transparent gaps.
        mediump float tipFade=1.-.24*smoothstep(.72,1.28,p.y);
        mediump float opacity=min(.69,segment*(7.58*density*tipFade));
        color+=tr*opacity*emission;
        tr*=1.-opacity;
        fume+=segment*hot.z*(.72+.28*holes);
    }
    // Preserve the dark bark and stone through the translucent flame edge.
#ifdef CAMP_CACHED
    if(rootSize[0].w>.5){
        // Keep the 3D thermal volume in the gaps. It no longer needs to
        // supply the entire bright surface, which used to hide the wood.
        float gas=max(fireFeet[0].w,max(fireFeet[1].w,fireFeet[2].w));
        float share=(rootSize[1].w>1.5?.33:.54)*smoothstep(.008,.22,gas)
                   *(1.-.46*smoothstep(.11,.45,wind))*(1.-.69*quench);
        color*=share;
        tr=mix(1.,tr,share);
    }
#endif
    vec3 outColor=bg*tr+vec3(1.)-exp(-color*(1.03-.21*min(.18,.19*fume)));
    // A sparse grey veil is preferable to a solid orange silhouette at the
    // outer edge of a flame.

    return mix(outColor,vec3(.33,.31,.30),min(.16,fume*.29));
}
void main(){
    vec3 v=normalize(vec3(mix(bounds.xz,bounds.yw,uv),-1.));
    vec3 d=v+2.*cross(eyeQuat.xyz,cross(eyeQuat.xyz,v)+eyeQuat.w*v);
    vec3 o=eyePos+seat;
    float t=seconds;
    float lit=(.66+.61*bed+.24*growth+.44*catchLight+.28*heat-.17*wind
        +.083*sin(2.61*t+1.83*sin(1.9*t))+.057*sin(5.41*t+2.18))*(1.-.78*coalState.x)+.25*rekindle;
    lit*=1.-.87*quench;
    // Most of the image is beyond the heated volume.
#ifndef CAMP_MESH
    if(d.y>.74 && o.y>.87){
        C=vec4(displayColor(scanned?shoreline(d,t):valley(d,t)),1.);return;
    }
#endif
    float hit=1000.,kind=-1.;
    vec3 n=vec3(0.,1.,0.),wood=vec3(0.),axis=vec3(1.,0.,0.);
    if(d.y<-.001){
        float ground=-o.y/d.y;
        vec3 g=o+d*ground;
        float r=length(g.xz);
        if(r<3.66){
            hit=ground;kind=0.;
        }
    }
    vec3 toward=vec3(0.,.10,0.)-o;
    vec3 offset=toward-d*dot(d,toward);
    if(!scanned&&dot(offset,offset)<1.07){
        if(!scanned&&abs(offset.y)<.167+abs(d.y)*1.01){
            for(int i=0;i<15;i++){
                stone(hit,n,kind,o,d,rockPos[i],rockScale[i]);
            }
        }
        if(distanceToRay(o,d,vec3(0.,.21,0.))<.71){
        if(!scanned){
        timber(hit,n,wood,axis,kind,o,d,vec3(-.43,.101,-.29),vec3(.415,.118,-.139),.114,1.);
        timber(hit,n,wood,axis,kind,o,d,vec3(.251,.087,-.39),vec3(.116,.090,.433),.098,2.);
        timber(hit,n,wood,axis,kind,o,d,vec3(-.413,.103,.257),vec3(.332,.164,.162),.096,3.);
        timber(hit,n,wood,axis,kind,o,d,vec3(-.327,.074,.394),vec3(-.092,.338,-.269),.094,4.);
        timber(hit,n,wood,axis,kind,o,d,vec3(.405,.095,.264),vec3(-.227,.362,-.285),.087,5.);
        timber(hit,n,wood,axis,kind,o,d,vec3(-.401,.153,-.104),vec3(.259,.302,.042),.073,6.);
        timber(hit,n,wood,axis,kind,o,d,vec3(-.27,.175,.332),vec3(.109,.313,-.125),.042,7.);
        timber(hit,n,wood,axis,kind,o,d,vec3(-.364,.07,.29),vec3(.129,.217,.34),.029,8.);
        }
        {
            if(distanceToRay(o,d,vec3(-.041,.039,.249))<.506){
                for(int i=0;i<12;i++)stone(hit,n,kind,o,d,coalPos[i],coalScale[i]);
            }
        }
        }
    }
    // Resolve the depth and coverage first. Skip the expensive gravel,
    // water and sky lookups behind opaque wood. Keep antialiased edge texels.
    vec4 face=vec4(0.);
    float faceDepth=1000.;
    if(scanned){
        vec2 coord=(uv-pitRect.xy)/pitRect.zw;
        if(all(lessThan(abs(coord-.5),vec2(.5)))){
            face=textureLod(pitColor,coord,0.);
            float z=textureLod(pitDepth,coord,0.).r;
            if(z<1.)faceDepth=.03/((1.-z)*(-v.z));
        }
    }
    vec3 col=face.rgb;
    if(face.a<.99999){
        vec3 behind;
        if(scanned)behind=coast(o,d,lit,t);
        else if(kind<0.)behind=valley(d,t);
        else{
            vec3 p=o+d*hit;
            float radius=length(p.xz);
            float wet=0.;
            if(kind==0.&&radius>2.43){
                wet=radius+.26*noise(p*2.7)+.094*noise(p*16.);
                wet=smoothstep(2.79,3.44,wet);
            }
            if(wet>=1.)behind=valley(d,t);
            else{
                behind=material(p,n,wood,kind,t,lit,d,hit,axis);
                if(wet>0.)behind=mix(behind,valley(d,t),wet);
            }
        }
        col+=(1.-face.a)*behind;
    }
    if(faceDepth<1000.)hit=faceDepth;
    // Broad phase for the two eye rays. Most of the image never comes
    // close to the transport grid, even for the widest crosswind.
    vec3 reach=toward+vec3(0.,.58,0.);
    vec3 miss=reach-d*dot(reach,d);
    float radius=1.09+.79*max(length(air[0].zw),length(air[1].xy));
    float ahead=dot(reach,d);
    if(ahead>-.68&&dot(miss,miss)<radius*radius){
        col=flame(o,d,col,hit,t);
#ifdef CAMP_CACHED
        if(rootSize[0].w>.5 && dot(miss,miss)<1.17){
            vec3 e=tongues(o,d,hit);
            // Existing pit colour is in display units. Combine via residual
            // transmittance so overlap rolls into gold instead of hard clipping.
            col+=max(vec3(0.),1.-col)*(1.-exp(-e));
        }
#endif
    }
    if(ahead<0.||dot(miss,miss)>2.43){
        C=vec4(displayColor(col),1.);return;
    }
    // Scatter light around the same centroid that illuminates the wood.
    // Once the last tongue dies there is no floating orange light source.
    float halo=distanceToRay(o,d,fireCentre+.091*vec3(air[0].z,1.,air[0].w));
    float bloom=lightMix.w>.5?min(1.72,lightMix.z):lit;
    col+=vec3(1.,.426,.125)*bloom*(.042*exp(-3.86*halo)+.088*exp(-8.8*halo));
    vec2 glowPoint=vec2(bankAngle.y,-bankAngle.x)*impact.w+.221*bankAngle;
    float breathGlow=distanceToRay(o,d,vec3(glowPoint.x,.189,glowPoint.y));
    col+=vec3(.112,.034,.007)*impact.z*exp(-8.8*breathGlow);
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
uniform vec2 bankAngle;
uniform vec2 gatherSoft;
uniform vec3 eyePos;
uniform float seconds;
uniform float sparkClock;
uniform vec4 cinder[48],trail[48],pitRect;
uniform highp sampler2D pitDepth;
uniform bool scanned;
out vec2 spot;
out float glow;
float seed(float id){return fract(sin(id*63.271+4.62)*8174.31);}
const float EVENT_TIME[8]=float[8](2.40,8.60,14.70,23.90,31.70,42.80,50.10,58.60);
const float EVENT_PAN[8]=float[8](-.72,.38,-.16,.64,-.51,.18,.77,-.32);
void main(){
    float i=float(gl_VertexID/6);
    float blast=length(air[0].xy);
    int ix=gl_VertexID%6;
    spot=vec2(ix==1||ix==2||ix==4?1.:-1.,ix==2||ix==4||ix==5?1.:-1.);
    // Spend 48 of the existing 128 slots on airborne carbon. Project the
    // motion in each eye, so an oblique puff can turn across the whole pit.
    if(i<48.){
        int id=int(i);
        vec4 ember=cinder[id],vel=trail[id];
        glow=ember.w*1.72;
        if(!scanned||glow<=0.){gl_Position=vec4(0.,0.,2.,1.);return;}
        vec3 u=ember.xyz-eyePos-vec3(0.,.77,2.24);
        vec3 p=u+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,u)+eyeQuat.w*u);
        vec3 v=vel.xyz+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,vel.xyz)+eyeQuat.w*vel.xyz);
        float z=-p.z;
        if(z<=.036){gl_Position=vec4(0.,0.,2.,1.);return;}
        vec2 l=bounds.xz,r=bounds.yw;
        vec2 uv=((p.xy/z-l)/(r-l)-pitRect.xy)/pitRect.zw;
        if(all(lessThan(abs(uv-.5),vec2(.5)))){
            float hit=textureLod(pitDepth,uv,0.).r;
            if(1.-.03/(z-.006)>hit){gl_Position=vec4(0.,0.,2.,1.);return;}
        }
        vec2 drift=v.xy+p.xy*v.z/z;
        float speed=length(drift);
        vec2 dir=speed<.001?vec2(0.,1.):drift/speed;
        float width=vel.w*(.76+.18*seed(i+2.));
        p.xy+=width*vec2(dir.y,-dir.x)*spot.x+dir*(width*1.31+min(.014,speed*.008))*spot.y;
        gl_Position=vec4((2.*p.xy-z*(r+l))/(r-l),z-.06,z);
        return;
    }
    // Reserve four sparks for each audible crack. Compute their position
    // from age rather than multiplying scene time by a changing speed.
    bool pop=i>=96.;
    int eventIndex=clamp(int((i-96.)*.25),0,7);
    float elapsed=mod(sparkClock-EVENT_TIME[eventIndex]+.056-.018*mod(i,4.)+64.,64.);
    float speed=.37+.41*seed(i+8.);
    float q=pop?clamp(elapsed/(.39+.51*seed(i+22.)),0.,1.):fract(seconds*speed+seed(i));
    float k=pop?q:q/speed;
    float travel=.32+q*(.65+.35*fuel.x)*(1.-.66*fuel.y)*(.53+1.54*seed(i+11.));
    float drift=.08*sin(4.*k+i)+.048*sin(7.*k+i*1.817);
    vec2 jet=mix(air[0].zw,air[1].xy,smoothstep(.05,.6,q));
    vec2 swirl=vec2(drift,.092*cos(3.7*k+i*4.63));
    vec2 originXZ=(vec2(.54*(seed(i+1.)-.5),.32*(seed(i+3.)-.5))+swirl*k)*
                  (1.-.28*gatherSoft.x);
    originXZ+=vec2(bankAngle.y,-bankAngle.x)*(impact.w*impact.z*.88*(1.-.61*q));
    originXZ+=jet*(.16+.86*seed(i+25.))*smoothstep(.0,.42,q);
    if(pop){
        originXZ.x=mix(.26*EVENT_PAN[eventIndex],originXZ.x,.55*q);
        originXZ.y=.106+.094*seed(i)+q*originXZ.y;
        travel=.31+q*(.78+.49*seed(i+7.)-.43*q);
    }
    vec3 origin=vec3(originXZ.x,travel+.17*air[1].w*q,originXZ.y);
    glow=(1.-smoothstep(.46,1.,q))*smoothstep(0.,.14,q)*
         (1.-smoothstep(.18,.44,seed(i+22.)-.38*blast-.26*fire.z));
    // More cinders are torn away in a gust but they don't stay white hot
    // all the way up. Keep the four audible crack events independent.
    glow*=.81*exp(-blast*(.41+1.35*q));
    if(pop)glow=smoothstep(.0,.08,q)*(1.-smoothstep(.15,.92,q))*(1.+.49*seed(i));
    origin.x-=.13*(1.-fuel.x);
    glow*=smoothstep(.0,.32,.11+.23*fuel.x+.36*blast-.28*seed(i+14.)+.25*fuel.z)*(1.-.85*fuel.y);
    // Short, sparse spits rather than a continuous fountain. The cinders
    // from recorded cracks keep their launch time and pan.
    float burst=.5+.5*sin(2.84*seconds+1.35*sin(1.3*seconds)+6.*seed(i+52.));
    if(!pop)glow*=.22+.78*smoothstep(.47,.96,burst+.29*blast);
    float width=.00139+.00373*seed(i+4.)+(pop?.0011:0.);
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
