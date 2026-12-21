#pragma once
// A single world-fixed mesh for both eyes. Vertex samples move the water
// before projection so a steep crest can genuinely hide the following one.
extern "C" const unsigned char stillfield_swell152[],stillfield_spindrift154[];
constexpr const char* SWELL_VS=R"GLSL(#version 300 es
precision highp float;
#ifndef BREAK_SPRAY
layout(location=0) in vec2 gridNode;
#else
out float sprayLight;
float spraySeed(uint n){
    n^=n>>16u; n*=0x7feb352du; n^=n>>15u;
    return float(n>>9u)*(1./8388608.);
}
#endif
uniform vec3 eyePos;
uniform vec4 eyeQuat,bounds;
uniform highp sampler2DArray sea;
uniform vec4 cycle;
uniform float seconds;
out vec3 world;
out vec4 swell;
out vec2 gradient;
out vec3 surf;
uniform vec4 roller,wash;
vec4 projectSea(vec3 point){
    vec3 rel=point-eyePos-vec3(0.,.77,2.24);
    vec3 q=rel+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,rel)+eyeQuat.w*rel);
    float z=-q.z;
    vec2 clip=(2.*q.xy-z*(bounds.yw+bounds.xz))/(bounds.yw-bounds.xz);
    return vec4(clip,z-.036,z);
}
vec4 field(vec2 q){
    return mix(textureLod(sea,vec3(q,cycle.x),0.),
               textureLod(sea,vec3(q,cycle.y),0.),cycle.z);
}
void main(){
#ifdef BREAK_SPRAY
    // Sample the breaking lip with the same displacement function used by
    // the triangles. Distribute short ballistic flights along the wave.
    uint id=uint(gl_VertexID);
    float phase0=spraySeed(id*3u+31u),rise=spraySeed(id*3u+32u);
    float age=fract(seconds*(2.45+1.37*rise)+phase0);
    float a=2.56*(spraySeed(id*3u+33u)-.5);
    vec2 arc=vec2(sin(a),-cos(a));
    float r=2.91+roller.x;
    float x0=arc.x*r/.79;
    vec2 samplePoint=arc*(r-clamp(x0,-4.,4.)*roller.w-.088+.103*(rise-.5));
    float z0=samplePoint.y+.39;
    vec2 node=vec2((samplePoint.x+.145*z0)/.79,z0);
#else
    vec2 node=gridNode;
#endif
    vec2 g=vec2(.79*node.x-.145*node.y,min(.0,node.y-.39));
    float edge=length(g)-2.91+.204*sin(1.71*node.x+.73*node.y)+.118*sin(2.61*node.y-3.13*node.x);
    float openSea=smoothstep(.6,10.8,edge);
    float t=seconds;
    vec2 phase=vec2(dot(node,vec2(.159,.512))-2.28*t,
                    dot(node,vec2(-.343,.655))-2.68*t+1.49);
    // A third, shorter train keeps the water from reading as one repeating
    // plane. It is phase-locked to the world clock, so both eyes and every
    // head turn see the same irregular crest.
    vec2 shortPhase=vec2(dot(node,vec2(.71,-.34))-4.63*t+2.17,
                         dot(node,vec2(-.54,-.22))-5.31*t-.73);
    vec4 shape=field(node/48.);
    // A sheltered shelf separates the small timed breakers from the squall.
    float exposed=smoothstep(3.2,17.4,edge);
    float amp=mix(.105,.61,openSea)+exposed*(.52+.58*cycle.w);
    float swellH=dot(sin(phase),vec2(.123,.078));
    float shortH=dot(sin(shortPhase),vec2(.026,.019));
    gradient=vec2(.159,.512)*(.123*cos(phase.x))+vec2(-.343,.655)*(.078*cos(phase.y));
    gradient+=vec2(.71,-.34)*(.026*cos(shortPhase.x))+vec2(-.54,-.22)*(.019*cos(shortPhase.y));
    float wave=(shape.r-.5)*1.35+swellH+shortH;
    // Shoaling begins several metres offshore. Compress the leading face
    // and pitch the lip towards shore. The shoreline bends around the spit
    // while the front is still almost straight out at sea.
    float level=-.026-.105*smoothstep(-.57,1.81,edge)-.187*openSea;
    float high=amp*wave;
    vec2 chop=(shape.gb-.5)*(-.51*amp);
    // Never evaluate detailed lip, run-up or breaker motion out at sea.
    // The highest possible roller centre is 6.26 m before skew. The
    // extra 2.74 m guard covers its decaying tail and lateral offsets.
#ifndef BREAK_SPRAY
    if(edge>9.){
        world=vec3(node.x+chop.x,level+high,node.y+chop.y);
        swell=vec4(edge,amp,wave,exposed);
        surf=vec3(0.);
        gl_Position=projectSea(world);
        return;
    }
#endif
    vec2 outwards=vec2(.79*g.x,g.y-.145*g.x)/max(.3,length(g));
    float reach=length(g)-2.91;
    float skew=roller.w*clamp(node.x,-4.,4.)+.11*sin(node.x*2.35+node.y*1.14)+
               .068*sin(node.x*5.2-node.y*1.8)+.065*wave;
    float dist=reach+.28*(edge-reach)+skew-roller.x-.085;
    float sharp=dist<0.?2.68:1.75;
    float crest=exp2(-1.45*dist*dist*sharp*sharp);
    // Short cross swells interrupt the breaking line. The irregularities
    // travel along it instead of rising in lockstep across the entire bay.
    float line=node.x+.43*node.y;
    float ragged=sin(line*4.8+.65*t)+.52*sin(line*8.95-t*1.35)+.25*sin(line*12.7+node.y*4.1);
    float curl=sin(line*2.15-1.17*t+.9*shape.g)+.42*sin(line*7.1+1.31*t);
    float ridge=.92*roller.y*crest*clamp(.77+.24*wave+.15*sin(node.x*3.4+node.y*1.69)
                                  +.14*ragged+.11*curl+.34*(shape.g-.5),.38,1.15);
    // Continue to move between the ten bigger recorded hits. A shorter
    // swell climbs the shelf, steepens and loses height on the gravel.
    float shelf=smoothstep(-.05,.86,edge)*(1.-smoothstep(3.,7.1,edge));
    float advancing=2.53*reach+3.46*t+.26*line+.54*wave+.185*ragged;
    float run=sin(advancing),slope=cos(advancing);
    float smallWave=.072*shelf*(.85+.22*curl+.39*wave);
    float shoulder=smallWave*(run+.235*(2.*run*run-1.));
    float undertow=exp2(-8.1*(dist+.49)*(dist+.49))*roller.y;
    high+=ridge+shoulder-.19*undertow;
    gradient+=outwards*(2.53*smallWave*slope*(1.+.94*run)/max(.10,amp));
    chop+=outwards*(.71*smallWave*slope);
    float v=clamp(-2.*dist*sharp*sharp*ridge,-.86,1.34);
    gradient+=outwards*v/max(.14,amp);
    // Pitch the free lip toward dry land as it tips. Depositing the foam
    // on this same surface lets the front occlude the receding trough.
    chop-=outwards*ridge*(.21+.46*roller.z);
    // An airy tongue rolls off the lip and spreads into broken white water.
    float lip=dist+.095+.071*ragged;
    float plunge=clamp(.58+.27*ragged+.22*curl+.44*wave,.05,1.);
    float spill=roller.z*exp2(-21.*lip*lip)*plunge;
    float froth=smoothstep(.72,1.14,run+.25*curl)*shelf;
    surf=vec3(spill+.28*froth,ridge+max(0.,shoulder),dist*roller.z);
    float sheet=1.-smoothstep(-.04,.68,edge);
    level=mix(level,-.014-.028*edge,sheet);
    high*=1.-.66*sheet;
    // Lift a tapered leading bore on the final swash over wet sand.
    float toe=edge-wash.x-.135+.052*ragged;
    float bore=.062*wash.y*exp2(-29.*toe*toe)*(.81+.22*ragged);
    high+=bore;
    gradient-=outwards*(39.8*toe*bore/max(.105,amp));
    world=vec3(node.x+chop.x,level+high,node.y+chop.y);
#ifdef BREAK_SPRAY
    float launch=smoothstep(.013,.18,ridge)*smoothstep(.042,.58,spill);
    float lifetime=age*(1.-age);
    world.xz+=age*(vec2(.056,.014)-outwards*(.047+.174*rise));
    world.y+=.008+lifetime*(.048+.58*rise*rise)*(.49+.51*launch);
    sprayLight=launch*lifetime*(1.72-.88*rise);
#endif
    swell=vec4(edge,amp,wave,exposed);
    gl_Position=projectSea(world);
#ifdef BREAK_SPRAY
    gl_PointSize=clamp((1.1+4.0*phase0)/max(.4,gl_Position.w)*3.9,1.35,6.8);
#endif
})GLSL";
constexpr const char* SPRAY_FS=R"GLSL(#version 300 es
precision highp float;
in float sprayLight;
uniform float emberTide;
out vec4 C;
void main(){
    vec2 p=gl_PointCoord*2.-1.;
    float intensity=max(0.,1.-dot(p,p));
    float a=sprayLight*intensity*intensity;
    C=vec4(mix(vec3(.47,.57,.65),vec3(.39,1.,.96),emberTide)*a,a);
})GLSL";
constexpr const char* SWELL_FS=R"GLSL(#version 300 es
precision highp float;
precision highp int;
in vec3 world;
in vec4 swell;
in vec2 gradient;
in vec3 surf;
uniform vec4 wash;
uniform highp sampler2D rockHeight;
uniform bool scannedRim;
uniform vec4 flamePoint;
uniform highp sampler2D froth;
out vec4 C;
uniform vec3 eyePos;
uniform float seconds;
uniform vec4 cycle;
uniform highp sampler2DArray sea;
uniform highp sampler2D deepSky,lakeTex;
)GLSL"
#include "bank156.glsl.inc"
R"GLSL(
void main(){
    // A pixel can span metres along a receding wave but millimetres
    // across it. Filter fine normals before shading their reflections.
    vec3 changeX=dFdx(world),changeY=dFdy(world);
    vec3 facet=cross(changeX,changeY);
    vec2 dx=changeX.xz,dy=changeY.xz;
    float span=sqrt(max(dot(dx,dx),dot(dy,dy)));
    if(swell.x<wash.x-.39){C=vec4(0.);return;}
    vec3 toSurface=world-eyePos-vec3(0.,.77,2.24);
    float dist=length(toSurface);
    vec3 D=toSurface/dist;
    vec2 st=world.xz/48.;
    // Anisotropic grazing views need a much larger footprint. Let short
    // crests merge gradually rather than aliasing into bright stripes.
    float lod=clamp(log2(max(max(.9,span*4.8),.0026*dist*dist)),0.,5.);
    vec4 shape=mix(textureLod(sea,vec3(st,cycle.x),lod),
                   textureLod(sea,vec3(st,cycle.y),lod),cycle.z);
    vec2 fineUV=world.xz*vec2(.142,.217)-vec2(.027,.172)*seconds;
    float windLod=clamp(log2(max(1.,span*112.)),1.12,7.);
    vec4 chop=textureLod(weatherMap,vec3(fineUV,0.),windLod);
    // Use the cellular detail tile instead of the second wind-chop
    // fetch on the beach. Pull foam ashore, then stretch it seaward.
    float shoal=1.-smoothstep(.82,2.38,swell.x);
    vec4 micro;
    if(swell.x<2.38){
        vec2 radial=world.xz/max(length(world.xz),.1);
        // Use the lifted face as well as horizontal position. A planar
        // lookup stretches the foam into long veins as a wave stands up.
        vec2 flow=radial*(.55*wash.x+.17*wash.w-.83*world.y);
        vec2 foamUV=mat2(.93,.368,-.368,.93)*(world.xz-flow)*vec2(.94,.81);
        foamUV+=.039*(chop.rg-.5)+seconds*vec2(.037,.068);
        micro=textureLod(froth,foamUV,clamp(log2(max(1.,span*351.)),.0,5.));
    }else{
        micro=textureLod(weatherMap,vec3(mat2(.80,-.60,.60,.80)*world.xz*.672-
                         vec2(.072,.164)*seconds,0.),windLod+1.62);
    }
    vec2 n=((shape.gb-.5)*1.88+gradient)*swell.y;
    // Knees and troughs are shadowed by the facing slope. Use the actual
    // displaced surface to keep the fine reflection on the correct facet.
    facet*=sign(facet.y)*inversesqrt(max(dot(facet,facet),1.e-19));
    n=mix(n,-facet.xz/max(.49,facet.y),.23*shoal);
    n+=((chop.rg-.5)*.572+(micro.rg-.5)*.412)*mix(.48,.98+.29*cycle.w,swell.w);
    vec3 N=normalize(vec3(-n.x,1.,-n.y));
    vec3 R=reflect(D,N);
    // Glints are broad reflections of the actual sky and shoreline.
    // Back slopes see mostly dark neighbouring waves.
    float f=clamp(1.+dot(N,D),.0,1.);
    float spec=.074+.765*f*f*f*f*f;
    float openSky=smoothstep(-.048,.097,R.y);
    vec2 lookup=.5+.4875*R.xz*inversesqrt(1.+max(0.,R.y));
    vec3 env=textureLod(lakeTex,lookup,3.).rgb;
    env=polarVeil(env,R,3.8);
    // Use the surface normal for the broken reflection. Broaden the disc
    // for unresolved ripples to avoid hot subpixel sparks at the horizon.
    float lunar=max(0.,dot(R,normalize(vec3(.39,.52,-.72))));
    float lobe=exp2((lunar-1.)*180.);
    env+=vec3(.33,.416,.574)*lobe*(.59+.87*lobe);
    float nearCliff=smoothstep(.15,.83,R.z);
    // Distort the same bank with the local wave normal. Land still occludes it.
    if(R.y>-.035 && R.y<.308&&dist>3.){
        vec3 bank=offshoreSky(env,R,chop.rg-.5,3.,scannedRim,world);
        env=mix(env,bank,smoothstep(3.,4.7,dist));
    }
    if(openSky>.001 && (nearCliff>.01||R.y<.14)){
        vec2 uv=vec2(.5+atan(R.x,-R.z)*.15915494,.5-asin(clamp(R.y,-.68,.7))*.63661977);
        vec4 shore=textureLod(deepSky,uv,3.);
        float shoreMask=max(shore.a,emberTide*smoothstep(.54,.72,-R.z));
        env=mix(shore.rgb,env,shoreMask);
    }
    float storm=cycle.w*swell.w;
    float rim=smoothstep(-.10,.32,swell.z);
    float highLight=.61+.34*rim+.17*max(0.,n.y);
    vec3 body=vec3(.024,.056,.075)*(.74+.66*rim);
    body+=vec3(.019,.059,.067)*smoothstep(.046,.37,n.y)*rim;
    vec3 color=body+max(env,vec3(.077,.099,.149))*vec3(.65,.84,1.07)*
                      (.208+.73*spec)*openSky*highLight;
    // Disturb the coherent crest line with eddies and smaller wind chop.
    float curl=1.46*(micro.g-.5)+.74*(chop.g-.5)+.85*(chop.b-.38);
    float lace=clamp(.33+1.51*micro.b+curl,.02,1.69);
    float cap=smoothstep(.011,.78,shape.a)*(.11+(.97+.82*storm)*swell.w)*(.68+.49*rim)*(.26+.78*lace);
    // Give the crest a continuous wet edge even where the foam atlas is
    // sparse. This is tied to the displaced lip, not a screen-space stripe.
    float crestFoam=smoothstep(.061,.55,surf.x)*smoothstep(.055,.242,surf.y);
    cap=max(cap,.57*crestFoam*clamp(.19+.91*micro.b+.48*curl,.09,1.));
    float hollow=smoothstep(-.06,.31,-surf.z)*(1.-smoothstep(.34,.75,-surf.z));
    color*=1.-.41*hollow*shoal;
    float alpha=1.;
    if(swell.x<2.38){
        float clumps=micro.a-.50;
        float bubbles=micro.b;
        float fingers=.137*curl+.22*clumps+.065*(chop.r-.5)+.083*swell.z;
        float fringe=swell.x-wash.x+fingers;
        float shallow=1.-smoothstep(.03,1.36,swell.x);
        float current=surf.x*(.58+.88*clumps+.44*curl);
        float rimWidth=.055+.13*wash.y+.061*wash.w;
        float lip=(1.-smoothstep(.02,rimWidth,abs(fringe-.031)))*(.26+.63*wash.y);
        float white=wash.y*(1.-smoothstep(.12,1.11,fringe))*(.50+.70*clumps);
        float streak=wash.w*smoothstep(.45,.87,micro.a+.16*curl)*.56;
        // Whitewater covers the spilling lip first. Thin bubble walls and
        // small clear windows are left as the sheet retreats over the stones.
        float broken=smoothstep(.34,.88,bubbles+.51*clumps+.24*curl);
        float raft=clamp((current+lip+white+streak)*(.26+1.08*broken),0.,.94);
        float thin=smoothstep(-.034,.31,fringe);
        alpha=mix(1.,smoothstep(-.047,.048,fringe)*(.23+.77*thin),shoal);
        alpha=max(alpha,raft*smoothstep(-.09,.02,fringe));
        color+=vec3(.010,.10,.118)*surf.y*(.66+.6*highLight);
        // Thin water over the lip transmits the cool sky and leaves a dark
        // pocket beneath it, making the break read as volume.
        color+=vec3(.017,.094,.132)*smoothstep(.023,.274,surf.y)*(.71+.52*openSky);
        color+=vec3(.02,.041,.046)*crestFoam*(.35+.65*openSky);
        color+=vec3(.046,.065,.09)*shallow*wash.w*spec;
        cap=mix(cap,max(raft,cap*(.31+.64*crestFoam)),shoal);
        highLight+=.14*surf.x+.09*wash.y*shallow;
    }
    if(scannedRim&&dist<34.){
        vec2 stRock=(world.xz+vec2(24.,40.))/48.;
        if(all(lessThan(abs(stRock-.5),vec2(.497)))){
            vec4 rock=textureLod(rockHeight,stRock,0.);
            float bed=(rock.r-.5)*3.4;
            float margin=rock.g*4.-1.;
            float gap=world.y-bed;
            float foam=(1.-smoothstep(.035,.26,abs(gap+.08*curl)))*smoothstep(-.96,-.55,bed);
            float shallow=1.-smoothstep(.07,.55,abs(gap));
            color*=1.-.34*shallow;
            // The nearest side of a boulder can be vertical. The signed
            // distance and its inward direction preserve that contact at low tide.
            vec2 inland=rock.ba*2.-1.;
            float contour=1.-smoothstep(.035,.31,abs(margin+.058*curl-.26*world.y));
            foam=max(foam,.77*contour);
            float facing=smoothstep(.04,.84,dot(R.xz,inland));
            float mask=facing*(1.-smoothstep(.14,1.96,margin))*
                       (1.-smoothstep(.11,.71,R.y))*openSky;
            color=mix(color,vec3(.023,.026,.031)+.063*body,mask*(.47+.41*spec));
            cap*=1.-.52*mask;
            cap=max(cap,foam*clamp((.18+.64*micro.b+.23*curl+.17*wash.y),0.,.85));
        }
    }
    color=mix(color,vec3(.432,.531,.636)*highLight,clamp(cap,.0,.93));
    if(emberTide>0.){
        // A thin skin of plankton lights up where the turbulent lip rolls
        // and where the run-up moves over stone. Preserve dark open pockets.
        float churn=clamp(surf.x*.83+.71*crestFoam+.48*wash.y*shoal,0.,1.);
        float agitation=clamp(cap*(.88+.52*churn)+.022*rim,0.,1.);
        float glimmer=smoothstep(.35,.91,micro.b+.22*curl+.20*(micro.a-.5));
        float mist=churn*(.16+.42*micro.b)+.32*agitation;
        float foamLight=agitation*(.42+.48*glimmer+.39*churn);
        float plankton=smoothstep(.52,.98,glimmer*agitation+.27*churn);
        vec3 blue=color*vec3(.38,.60,.69)*(1.-.77*agitation);
        blue+=vec3(.0,.138,.187)*mist+vec3(.018,.668,.616)*foamLight;
        blue+=vec3(.395,.247,.238)*plankton;
        blue+=vec3(.0,.032,.055)*rim*openSky;
        color=mix(color,blue,emberTide);
    }
    if(scannedRim&&swell.x<7.){
        // Keep the sheltered water dark. Foam still catches cooler sky light.
        float sheltered=1.-smoothstep(.48,6.86,swell.x);
        color*=1.-sheltered*(.48-.24*cap);
        vec3 delta=flamePoint.xyz-world;
        float range2=dot(delta,delta);
        vec3 L=delta*inversesqrt(range2+.0001);
        // From the seat a mirror image would be on dry ground. The warm
        // parts visible on the water are tilted facets and breaking bubbles.
        float grazing=max(0.,dot(N,L));
        float scatter=.082+.38*cap+.14*surf.y;
        float returnRay=max(0.,dot(R,L));
        // Only a narrow family of wave slopes reflects the moving source.
        // Fine chop breaks the streak into transient yellow pinpoints.
        float facing=smoothstep(.012,.22,grazing);
        float glints=(.34*pow(returnRay,16.)+2.35*pow(returnRay,95.))*
                    (.26+.74*facing)*(.37+1.62*micro.b);
        float slope=1.+.32*curl+.56*(micro.b-.5);
        float irradiance=(.085+min(2.4,flamePoint.w))*sheltered/(1.6+range2);
        float glow=irradiance*(scatter*(.54+2.35*grazing)*slope+glints);
        color+=mix(vec3(.946,.456,.144),vec3(1.,.705,.376),min(1.,glints))*min(.37,glow);
    }
    // Atmospheric scattering hides individual far ripples, leaving
    // animated silhouettes all the way to the distant ridge.
    // The light under the rain is most visible between the dark crests.
    float toward=dot(D.xz,vec2(squall.x,-squall.y));
    color+=vec3(.054,.075,.122)*squall.z*smoothstep(.949,.999,toward)*
           (.18+1.3*spec)*openSky*swell.w;
    float haze=smoothstep(16.,74.,dist);
    color=mix(color,mix(vec3(.078,.096,.129),vec3(.05,.13,.16),emberTide),haze*.83);
    alpha*=1.-smoothstep(80.,178.,dist);
    C=vec4(color*alpha,alpha);
})GLSL";

#include "ledge156.h"
#include "fjord164.h"
#include "rain163.h"
struct Swell {
    SeaRain rain;
    WorldLayer spray;
    GLint sprayMap=-1,sprayCycle=-1,sprayRoller=-1,sprayWash=-1;
    Fjord164 fjord;
    Ledge156 ledge; GLint scanLoc=-1,flameLoc=-1;
    WorldLayer pass;
    GLuint map=0,frame=0,depth=0,color=0,grid=0,coords=0,indices=0;
    GLint cycle=-1,washLoc=-1,rollerLoc=-1,squallLoc=-1;
    GLuint foam=0;
    GLsizei count=0;
    bool compact=false;
    int W=CampClarity::width,H=CampClarity::height;
    CampClarity::Size extent{W,H};
    // Keep sea depth and coverage at uniform density. Applying a second
    // foveation pass here can make foam sparkle near the edge of the view.
    static CampClarity::Size compactSea(int w,int h,bool low){
        if(!low)return CampClarity::sea(w,h);
        // Keep per-eye aspect when scaling the offscreen pass. Use the same
        // dimensions for allocation, the viewport and the sampling clamp.
        return {std::max(4,int(std::min(w,1216)*.75f)&~3),
                std::max(4,int(std::min(h,1344)*.75f)&~3)};
    }
    void allocateColor(){
        glGenTextures(1,&color);glBindTexture(GL_TEXTURE_2D,color);
        glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,W,H);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        for(GLenum k:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T})glTexParameteri(GL_TEXTURE_2D,k,GL_CLAMP_TO_EDGE);
    }
    void create(bool low){
        compact=low;
        auto size=compactSea(CampClarity::width,CampClarity::height,compact);
        W=size.w;H=size.h;extent=size;
        pass.create(SWELL_VS,SWELL_FS);
        if(!pass.id)return;
        glUseProgram(pass.id);
        glUniform1i(glGetUniformLocation(pass.id,"sea"),1);
        glUniform1i(glGetUniformLocation(pass.id,"weatherMap"),2);
        squallLoc=glGetUniformLocation(pass.id,"squall");
        cycle=glGetUniformLocation(pass.id,"cycle");
        rollerLoc=glGetUniformLocation(pass.id,"roller");
        washLoc=glGetUniformLocation(pass.id,"wash");
        glUniform1i(glGetUniformLocation(pass.id,"froth"),3);
        scanLoc=glGetUniformLocation(pass.id,"scannedRim"); flameLoc=glGetUniformLocation(pass.id,"flamePoint");
        glUniform1i(glGetUniformLocation(pass.id,"rockHeight"),4);
        ledge.create();
        if(ledge.count){
            fjord.create();
            rain.create();
            std::string source(SWELL_VS);
            source.insert(source.find('\n')+1,"#define BREAK_SPRAY\n");
            spray.create(source.c_str(),SPRAY_FS);
            if(spray.id){
                sprayMap=glGetUniformLocation(spray.id,"sea");
                sprayCycle=glGetUniformLocation(spray.id,"cycle");
                sprayRoller=glGetUniformLocation(spray.id,"roller");
                sprayWash=glGetUniformLocation(spray.id,"wash");
            }
        }
        glUseProgram(pass.id);
        glActiveTexture(GL_TEXTURE3);glGenTextures(1,&foam);glBindTexture(GL_TEXTURE_2D,foam);
        glTexStorage2D(GL_TEXTURE_2D,10,GL_RGBA8,512,512);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,512,512,GL_RGBA,GL_UNSIGNED_BYTE,stillfield_spindrift154);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glActiveTexture(GL_TEXTURE1);glGenTextures(1,&map);glBindTexture(GL_TEXTURE_2D_ARRAY,map);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY,9,GL_RGBA8,256,256,128);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,0,0,256,256,128,GL_RGBA,GL_UNSIGNED_BYTE,stillfield_swell152);
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        GLint prev;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&prev);
        glGenFramebuffers(1,&frame);glBindFramebuffer(GL_FRAMEBUFFER,frame);
        allocateColor();
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
        glGenRenderbuffers(1,&depth);glBindRenderbuffer(GL_RENDERBUFFER,depth);
        glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,W,H);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
        bool valid=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        glBindFramebuffer(GL_FRAMEBUFFER,prev);glBindRenderbuffer(GL_RENDERBUFFER,0);
        glActiveTexture(GL_TEXTURE0);
        if(!valid||glGetError()!=GL_NO_ERROR){clear();return;}
        // A shared logarithmic radial mesh. About 10 cm steps near shore,
        // larger facets out in the haze. No view-dependent resampling.
        // A denser near-field grid makes the breaking lip a real silhouette
        // instead of a low-resolution strip. The index count remains below
        // the 16-bit primitive-restart limit.
        constexpr int rays=208,rings=128;
        const int angular=compact?152:rays;
        std::vector<float> p;
        std::vector<uint16_t> faces;
        for(int i=0;i<rings;i++){
            // Allocate the extra rings to the breaking region. A constant
            // exponent would spend them beyond the 178 m fade instead.
            float r=i<64?1.64f+.079f*i:6.696f*std::exp(.0535f*(i-64));
            for(int j=0;j<angular;j++){
                float az=j*(6.28318530718f/angular);
                p.push_back(r*std::sin(az));p.push_back(r*std::cos(az));
            }
        }
        for(int i=0;i<rings-1;i++){
            for(int j=0;j<=angular;j++){
                int k=i*angular+j%angular;
                faces.push_back(uint16_t(k));faces.push_back(uint16_t(k+angular));
            }
            faces.push_back(65535);
        }
        glGenVertexArrays(1,&grid);glBindVertexArray(grid);
        glGenBuffers(1,&coords);glBindBuffer(GL_ARRAY_BUFFER,coords);
        glBufferData(GL_ARRAY_BUFFER,p.size()*sizeof(float),p.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,8,nullptr);
        glGenBuffers(1,&indices);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,indices);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,faces.size()*sizeof(uint16_t),faces.data(),GL_STATIC_DRAW);
        glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,0);
        if(glGetError()==GL_NO_ERROR)count=GLsizei(faces.size());
        __android_log_print(ANDROID_LOG_INFO,TAG,"3D sea ready %dx%d, coast %d triangles",W,H,ledge.count/3);
    }
    void draw(const Picture&s,const XrPosef&e,const XrFovf&f,int w,int h,float storm,const ShoreBreak &front,const OffshoreCell &cell,const HearthLight &light){
        GLint prev;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&prev);
        extent=compactSea(w,h,compact);
        glBindFramebuffer(GL_FRAMEBUFFER,frame);glViewport(0,0,extent.w,extent.h);
        glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDepthFunc(GL_LESS);
        const GLfloat empty[4]={},farPlane=1.f;
        glClearBufferfv(GL_COLOR,0,empty);glClearBufferfv(GL_DEPTH,0,&farPlane);
        ledge.draw(s,e,f,front,cell,light);
        // Share the scanned material array still bound on unit zero.
        fjord.draw(s,e,f,cell);
        if(ledge.count){glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);}
        glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,foam);
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D_ARRAY,map);
        pass.set(s,e,f);glUniform1i(scanLoc,ledge.count>0);
        glUniform4f(flameLoc,light.centre[0],light.centre[1],light.centre[2],light.flux);
        glUniform4fv(squallLoc,1,cell.state);
        glUniform4fv(rollerLoc,1,front.roller);glUniform4fv(washLoc,1,front.wash);
        float k=8.f*std::fmod(std::max(0.f,s.liveSeconds),16.f);
        glUniform4f(cycle,std::floor(k),std::fmod(std::floor(k)+1.f,128.f),k-std::floor(k),storm);
        glBindVertexArray(grid);glEnable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
        glDrawElements(GL_TRIANGLE_STRIP,count,GL_UNSIGNED_SHORT,nullptr);
        glDisable(GL_PRIMITIVE_RESTART_FIXED_INDEX);glBindVertexArray(vao);
        if(ledge.count && spray.id && front.roller[2]>.01f){
            spray.set(s,e,f);
            glUniform1i(sprayMap,1);
            glUniform4fv(sprayRoller,1,front.roller);glUniform4fv(sprayWash,1,front.wash);
            glUniform4f(sprayCycle,std::floor(k),std::fmod(std::floor(k)+1.f,128.f),k-std::floor(k),storm);
            glDepthMask(GL_FALSE);
            glDrawArrays(GL_POINTS,0,compact?1800:3200);
            glDepthMask(GL_TRUE);
        }
        if(ledge.count)rain.draw(s,e,f,extent.w,cell,storm,compact);
        const GLenum unused=GL_DEPTH_ATTACHMENT;
        glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&unused);
        glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glBindFramebuffer(GL_FRAMEBUFFER,prev);glViewport(s.viewportX,s.viewportY,w,h);
        glBindTexture(GL_TEXTURE_2D,color);glActiveTexture(GL_TEXTURE0);
    }
    void clear(){
        fjord.clear();spray.clear();rain.pass.clear();ledge.clear();pass.clear();glDeleteTextures(1,&foam);foam=0;glDeleteTextures(1,&map);glDeleteTextures(1,&color);
        glDeleteFramebuffers(1,&frame);glDeleteRenderbuffers(1,&depth);
        glDeleteVertexArrays(1,&grid);glDeleteBuffers(1,&coords);glDeleteBuffers(1,&indices);
        count=0;map=frame=depth=color=grid=coords=indices=0;
    }
};
