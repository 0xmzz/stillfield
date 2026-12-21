#pragma once
// Each eye projects an enclosing box into its own frustum. The atlas zooms
// into that rectangle and can follow the viewer all the way around the pit.
extern "C" const unsigned char stillfield_bank[],stillfield_bank_end[],stillfield_timber[],stillfield_timber_end[];
extern "C" const unsigned char stillfield_granite[],stillfield_soil[];
constexpr const char *SHORE_VS=R"GLSL(#version 300 es
precision highp float;
layout(location=0) in vec3 point;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 st;
layout(location=3) in vec4 params;
layout(location=4) in vec4 chunk;
uniform vec3 endA[8],endB[8];
uniform vec4 joints[8],movePiece[24],rotatePiece[24],flake[48],turn[48];
uniform vec3 eyePos;
uniform vec4 eyeQuat,bounds,pitRect;
uniform vec4 thermal[24];
uniform vec4 weathering[24];
uniform highp sampler2DArray rayField;
uniform vec4 rayWeights[2],rayLobes[6];
uniform vec4 lightMix;
out vec3 p,n;
out vec2 tex;
out vec4 hist;
out vec4 age;
out vec3 meta;
out vec4 visible;
out vec4 shelter;
out float indirect;
out float shed;
out vec2 broken;
flat out int kind;
vec3 spinBy(vec4 q,vec3 v){return v+2.*cross(q.xyz,cross(q.xyz,v)+q.w*v);}
void main(){
    p=point;n=normal;tex=st;
    kind=int(round(params.x));
    bool cap=kind>=51&&kind<=58;
    bool flakeBody=kind>=31&&kind<=38;
    bool timber=(kind>0&&kind<40)||kind==41||cap;
    int id=kind==41?2:kind%10-1;
    shed=-1.;broken=vec2(0.);
    if(timber){
        int k=flakeBody?int(chunk.w)/64:int(chunk.w);
        vec3 a=endA[id],span=endB[id]-a;
        vec4 q=rotatePiece[k],shift=movePiece[k];
        vec3 centre=a+span*clamp(dot(p-a,span)/dot(span,span),0.,1.);
        p=spinBy(q,centre+(p-centre)*shift.w)+shift.xyz;
        n=spinBy(q,n);
        if(flakeBody){
            int j=int(chunk.w)%64;
            vec4 state=flake[j];
            if(state.w>=0.){
                p=state.xyz+spinBy(turn[j],point-chunk.xyz)*1.38;
                n=spinBy(turn[j],normal);
                shed=state.w;
            }else{
                p+=spinBy(q,point-chunk.xyz)*.38;
            }
        }else if(chunk.y>.5){
            vec4 split=joints[id];
            broken.x=chunk.y<1.5?split.z:split.w;
            broken.y=chunk.y<1.5?split.x:split.y;
            // Keep the paired faces hidden inside intact wood, including
            // the V groove, until the corresponding joint actually opens.
            if(cap&&broken.y<=0.){gl_Position=vec4(0.,0.,2.,1.);return;}
        }
    }
    vec3 q=p-eyePos-vec3(0.,.77,2.24);
    q=spinBy(vec4(-eyeQuat.xyz,eyeQuat.w),q);
    float z=-q.z;
    vec2 l=bounds.xz,r=bounds.yw;
    vec2 clip=(2.*q.xy-z*(r+l))/(r-l);
    clip=(clip+z*(1.-2.*pitRect.xy-pitRect.zw))/pitRect.zw;
    gl_Position=vec4(clip,z-.06,z);
    meta=params.yzw;
    // Interpolate in linear irradiance, not in encoded light. These five
    // lookups happen on vertices, once per eye, never inside the gas march.
    visible=vec4(1.);
    shelter=vec4(1.,1.,0.,0.);
    indirect=0.;
    int slot=timber&&!flakeBody?int(chunk.x):gl_VertexID;
    ivec2 cell=ivec2(slot&255,256+(slot>>8));
    if(lightMix.y>0.){
        vec4 a=texelFetch(rayField,ivec3(cell,2),0);
        vec4 b=texelFetch(rayField,ivec3(cell,3),0);
        indirect=dot(a*a,rayWeights[0])+dot(b*b,rayWeights[1]);
        shelter=texelFetch(rayField,ivec3(cell,4),0);
        shelter.b*=shelter.b;
        visible=vec4(.46+.54*shelter.g);
    }
    if(lightMix.x>0.){
        vec4 a=texelFetch(rayField,ivec3(cell,0),0);
        vec4 b=texelFetch(rayField,ivec3(cell,1),0);
        vec4 direct;
        for(int j=0;j<3;j++)
            direct[j]=dot(a,rayLobes[2*j])+dot(b,rayLobes[2*j+1]);
        direct.w=dot(a,rayWeights[0])+dot(b,rayWeights[1]);
        visible=mix(visible,direct,lightMix.x);
    }
    age=vec4(0.);
    hist=vec4(0.);
    if(timber){
        // The visibility cache describes the original stack. Reduce its
        // influence as each receiver leaves its old position. The moving
        // lights, the ember map and the depth buffer use the new geometry.
        float drift=(cap||shed>=0.)?1.:smoothstep(.012,.115,length(p-point));
        indirect*=1.-drift;
        visible=mix(visible,vec4(.55+.27*max(n.y,0.)),drift);
        shelter.xyz=mix(shelter.xyz,vec3(.69,.31+.34*n.y,.083*(1.-n.y)),drift);
        float pos=clamp((params.y-.11)/.39,0.,1.999);
        int k=((kind==41?3:kind%10)-1)*3+int(pos);
        hist=mix(thermal[k],thermal[k+1],fract(pos));
        age=mix(weathering[k],weathering[k+1],fract(pos));
    }
}
)GLSL";
constexpr const char *SHORE_FS=R"GLSL(#version 300 es
precision highp float;
precision highp int;
in vec3 p,n;
in vec2 tex;
in vec4 hist;
in vec4 age;
in vec3 meta;
in vec4 visible;
in vec4 shelter;
in float indirect;
in float shed;
in vec2 broken;
flat in int kind;
uniform highp sampler2DArray granite,hearth,surfaceTex;
uniform highp sampler2D soilMap;
uniform highp sampler2D emberField;
uniform float bounceGain;
uniform vec3 lamp,eyePos,fuel;
uniform highp sampler2DArray splitTex;
uniform bool splitReady;
uniform vec4 fireSpots[3];
uniform vec4 fireFeet[3];
uniform vec4 lightMix;
uniform float lampPower,seconds,rustle;
uniform vec4 impact,fire;
uniform vec2 coalState,gatherSoft;
out vec4 C;
vec3 normalMap(vec3 N,vec2 bump,vec3 dx,vec3 dy,vec2 u,vec2 v){
    vec3 a=cross(dy,N),b=cross(N,dx);
    vec3 T=a*u.x+b*v.x;
    vec3 B=a*u.y+b*v.y;
    float inv=inversesqrt(max(1.e-24,max(dot(T,T),dot(B,B))));
    return normalize(N+(T*bump.x+B*bump.y)*inv);
}
vec3 glow(float e){
    e=max(0.,e);
    // Low coals read as oxblood. Compression in red leaves room for
    // amber and ivory to emerge in the narrow hottest cuts.
    return 1.-exp(-vec3(3.43*e,.18*e+1.79*e*e,.047*e+.53*e*e*e));
}
void main(){
    vec3 N=normalize(n);
    vec3 posX=dFdx(p),posY=dFdy(p);
    vec2 UVX=dFdx(tex),UVY=dFdy(tex);
    vec3 eye=eyePos+vec3(0.,.77,2.24);
    vec3 V=normalize(eye-p);
    float r=length(p.xz);
    vec3 albedo;
    float ao=meta.y,rough=.85,glint=.0;
    float release=0.,open=1.;
    float blow=impact.z*exp(-34.*(p.x-impact.w)*(p.x-impact.w));
    if(kind==0){
        vec4 stone=texture(granite,vec3(tex,0.),-.38);
        vec4 relief=texture(granite,vec3(tex,1.),-.27);
        N=normalMap(N,vec2(2.,-2.)*(relief.xy-.5)*1.45,posX,posY,UVX,UVY);
        rough=clamp(.24+1.41*(relief.a-.43),.36,.96);
        float soil=1.-smoothstep(.42,.63,r);
        albedo=stone.rgb*(1.16-.46*soil);
        ao=.25+.75*stone.a;
        open=1.-.73*soil;
        glint=.93;
        float warmth=textureLod(soilMap,.5+p.xz/3.2,1.34).a*(1.-smoothstep(.48,.605,r));
        // Granite reflects firelight. Only the broken cinder crust inside
        // the ring can be incandescent, with dark islands between coals.
        float clinker=smoothstep(.33,.64,.59*relief.b+.41*stone.r);
        release=warmth*warmth*(.074+.15*fuel.x+.056*fuel.y+.56*blow)*(.13+.97*clinker);
        float damp=1.-smoothstep(-.012,.077,p.y+.065*(relief.b-.93));
        albedo*=1.-.33*damp;
        rough-=.13*damp;
    }else if(kind<0){
        vec4 stone=texture(hearth,vec3(tex*.43,1.));
        albedo=vec3(.69,.66,.61)*stone.r;
        open=.29;
    }else{
        bool chip=kind==40||shed>=0.;
        vec2 st=chip?tex:tex*vec2(1.62,1.35);
        vec4 carbon=texture(surfaceTex,vec3(st,1.),.14);
        float cracks=smoothstep(.15,.83,carbon.a);
        float a=meta.x;
        float texturePhase=.5+.5*sin(p.z*31.+sin(p.x*19.+float(kind%10))*2.9+7.*p.y);
        float pulse=.91+.09*sin(seconds*2.7+texturePhase*5.+p.x*13.);
        float seat=1.-.12*gatherSoft.y+.045*coalState.y;
        if(chip){
            float ash=smoothstep(.50,1.08,a+.25*N.y-.17*meta.z);
            albedo=mix(vec3(.092,.077,.069),vec3(.365,.322,.281),ash)*(.26+1.33*carbon.r);
            float heat=(.23+.46*fuel.x+.26*fire.y+.37*fuel.y+.68*blow+.22*fuel.z)*pulse;
            float side=clamp(.65-.42*N.y-.22*N.z,0.,1.);
            // The very first sound after rest can flutter exposed cinders
            // before a new cycle is confirmed. No temperature is added.
            float flutter=.5+.5*sin(p.z*58.+texturePhase*9.+seconds*12.);
            heat*=1.+rustle*coalState.x*flutter;
            float seam=smoothstep(.18,.88,cracks+.18*texturePhase);
            release=seat*heat*(.008+meta.z*(.033+.21*side+.97*seam*seam))*(1.-.89*ash);
            if(shed>=0.){
                albedo=vec3(.19,.168,.146)*(.32+1.06*carbon.r);
                release=(.06+.34*cracks)*heat+.93*shed*(.44+.56*cracks);
            }
            open=.46;
        }else{
            vec4 bark=texture(hearth,vec3(tex.yx*vec2(.65,.58),0.),-.41);
            vec4 fibre=texture(surfaceTex,vec3(tex*vec2(1.08,1.75),0.),-.16);
            vec3 fresh=vec3(1.04,.78,.56)*bark.r;
            vec2 bump=(bark.bg-.5)*2.65;
            if(kind>=11){
                fresh=vec3(.86,.64,.437)*(.32+.89*fibre.r)*(.52+1.01*bark.r);
                bump=(fibre.gb-.5)*1.71;
                if(kind>=21&&kind<31){
                    vec2 tc=tex-.5+vec2(.048,-.039);
                    float rings=sin(148.*length(tc*vec2(.89,1.08))+bark.r*6.+1.2*sin(tc.x*19.)+1.7*sin(tc.y*15.));
                    float split=pow(.5+.5*sin(7.*atan(tc.y,tc.x)+bark.a*1.41),47.);
                    fresh=vec3(.507,.348,.206)*(.65+.57*bark.r+.116*rings-.59*split);
                    bump=(bark.gb-.5)*1.13;
                }
            }
            float contact=1.-smoothstep(.14,.55,r+.075*(texturePhase-.5));
            float inner=clamp(.31-.41*N.y-.36*N.z+.33*contact,0.,1.);
            float scar=clamp(.18+.64*contact+.62*hist.y+.20*hist.x+.35*inner
                         +.29*(texturePhase-.5)-.63*bark.r+.24*meta.z,0.,1.);
            // Ash clings to the upper rims. Dark channels open in the grain
            // and persist when a gust strips off the loose surface layer.
            float exposed=smoothstep(.15,.80,age.z+.26*hist.w);
            float charred=kind>=31?1.:smoothstep(.21,.89,scar+.24*age.y);
            float dust=smoothstep(.065,.61,age.x*(.84+.37*N.y)+.21*(carbon.r-.38))*
                       (.96-.83*cracks)*charred;
            cracks=max(cracks,smoothstep(.09,.62,carbon.a)*exposed);
            vec3 charcoal=vec3(.135,.119,.10)*(.16+1.34*carbon.r+.51*bark.r);
            charcoal+=vec3(.15,.142,.133)*smoothstep(.68,.95,carbon.r)*smoothstep(.08,.75,hist.y);
            albedo=mix(fresh,charcoal,charred);
            albedo=mix(albedo,vec3(.546,.531,.512)*(.43+.83*carbon.r),dust);
            N=normalMap(N,mix(bump,(carbon.gb-.5)*2.08,charred),posX,posY,UVX,UVY);
            float furnace=clamp(.51*contact+.82*hist.x+.69*hist.w,0.,1.);
            float air=.87*hist.w+.54*blow;
            float heat=(.064+.53*hist.x+.21*hist.z+.18*fire.y+.19*fuel.y+.14*fuel.z+air)*pulse;
            // Bury glowing channels between dull plates of carbon. The
            // moving heat front leaves some neighbouring grain unburnt.
            float fissure=max(meta.z*meta.z*.71,cracks*(.45+.67*texturePhase));
            float bank=.39+.61*smoothstep(.14,.81,contact*.47+hist.x*.43+.33*air-.43*fibre.r);
            float hotChannel=fissure*fissure*bank;
            release=seat*heat*furnace*(.003+.022*inner*inner+1.21*hotChannel*(.23+inner+.31*air))*charred;
            release*=(1.-.85*dust)*(1.-.39*age.y)*(1.+.27*exposed);
            ao*=.71+.29*smoothstep(-.02,.16,p.y);
            glint=.32;
            if(splitReady && (kind<31 || kind==41)){
                // Grain coordinates are fixed in the mesh. The pattern does
                // not crawl with the turbulent flame or follow the viewer.
                bool wall=kind==41;
                bool end=kind>=21 && !wall;
                float id=wall?3.:float(kind%10);
                vec2 flow=tex*vec2(.79,id>6.?.57:1.04)+id*vec2(.137,.287);
                if(wall)flow.y=.86+tex.y*.087;
                vec4 tile=texture(splitTex,vec3(flow,3.),-.43);
                vec2 uv=tex.yx*vec2(1.,.55)+id*vec2(.153,.31);
                vec4 crust=texture(splitTex,vec3(uv,0.),-.35);
                vec4 grain=texture(splitTex,vec3(uv,1.),-.27);
                float low=1.-grain.b;
                // The aperture is prefiltered by the atlas mip chain. A
                // subpixel crack should lose width, not all its radiance.
                float cut=smoothstep(.072,.61,tile.a);
                float under=1.-smoothstep(.20,.64,tile.b);
                float checks=smoothstep(.058,.184,crust.a);
                float score=0.,coal=0.;
                for(int j=0;j<3;j++){
                    vec3 d=(p-fireFeet[j].xyz)*vec3(9.2,15.,13.);
                    score+=fireFeet[j].w*max(0.,1.-dot(d,d));
                    coal=max(coal,max(0.,1.-.56*dot(d,d)));
                }
                // Vary the ignition threshold over the surface. The face
                // near the coals carbonizes before its outer shoulder.
                float grade=.20*texturePhase+.22*low+.29*under+.14*meta.z+.15*carbon.r;
                float edge=1.-smoothstep(.26,.51,r+.038*(texturePhase-.5));
                float cooked=.21*contact+.17*inner+max(.42*age.z,.28*hist.x+.19*age.w)
                             +.53*hist.y+.24*age.y+.52*grade+.18*score;
                float black=smoothstep(.49,.93,cooked)*(.3+.70*edge);
                float layer=smoothstep(.30,.87,.61*age.w+.68*hist.y+.49*hist.x+
                            .27*age.z+.26*grade+.26*score);
                float depth=tile.b;
                vec2 faceNormal=vec2(1.43,-1.43)*(grain.gr-.5);
                vec2 coalNormal=(tile.rg-.5)*1.62+faceNormal*.83;
                if(end){
                    vec2 axes=vec2(1.-2.*float(kind%2),1.-2.*float((kind/2)%2));
                    vec2 at=.5+clamp(axes*(tex-.5)*.98,vec2(-.49),vec2(.49));
                    vec4 rings=texture(splitTex,vec3(at,2.),-.39);
                    fresh=rings.rgb*(.82+.27*grain.b);
                    faceNormal*=.36;
                    cut=smoothstep(.22,.61,rings.a);
                    checks=cut;
                    black*=.57;
                    layer*=.43;
                }else if(wall){
                    float middle=1.-smoothstep(.05,.46,abs(tex.y-.5));
                    black=max(black,.66+.33*middle);
                    cut=max(cut,middle*smoothstep(.18,.74,low+.24*texturePhase));
                    layer*=.19+.81*middle;
                    coalNormal*=.56;
                    depth*=.9-.53*middle;
                }else{
                    // Diffuse unburnt heartwood contrasts with darker bark.
                    float split=kind>=11?1.:0.;
                    fresh=mix(vec3(.48,.345,.216)*(.27+.94*bark.r),
                              vec3(.56,.39,.229)*(.26+.85*fibre.r),split)*
                              (.42+1.07*grain.b)*(.64+.55*crust.r);
                    fresh*=.77+.53*bark.r+.23*fibre.r;
                }
                vec2 grad=vec2(.79,id>6.?.57:1.04);
                N=normalMap(normalize(n),mix(faceNormal,coalNormal,black),
                            posX,posY,UVX*grad,UVY*grad);
                float frost=smoothstep(.34,.71,age.x*.84+.35*age.y+.114*age.z+
                            .34*depth+.18*grain.a+.11*n.y+.097*texturePhase-.15*hist.w);
                float cap=(.33+.67*smoothstep(.21,.62,depth))*(1.-.88*cut);
                vec3 plate=vec3(.14,.134,.132)*(.12+1.36*depth)*
                           (.21+1.55*crust.r+.93*carbon.r);
                plate+=vec3(.31,.306,.30)*frost*cap*(.33+.99*grain.b)*(.64+.88*carbon.r);
                albedo=mix(fresh,plate,black);
                // Hot light comes from below the lips. The nearest coals
                // stay lit in a gust even though the open gas has dispersed.
                float pocket=clamp(.25*inner+.19*texturePhase+.24*low+.11*contact+
                            .39*score+.17*under+.11*meta.z+.09*carbon.r,0.,1.);
                float interior=smoothstep(.51,.94,pocket+.09*hist.x+.066*age.z+.19*coal+.09*hist.w);
                float intensity=seat*pulse*(.47*hist.x+.21*age.w+.41*hist.w+
                                .23*blow+.31*score+.13*hist.z+.14*fuel.z);
                float deep=mix(checks*.40,max(cut,.46*checks),layer);
                float edges=under*(tile.a+.18)*layer*interior;
                float fissures=deep*(.045+1.32*interior*interior)+.21*edges;
                // Open checks along the grain as the local section is
                // consumed. A cooler lip outlines a deeper incandescent cut.
                if(!end){
                    float splitAge=smoothstep(.058,.54,age.y*.96+hist.y*.33);
                    float seam=abs(fract(tex.y*6.8+id*.372+.19*grain.g+
                                     .023*sin(tex.x*17.+id)+.032*crust.r)-.5);
                    float extent=smoothstep(.16,.72,splitAge+.21*under+.22*low-.14*texturePhase);
                    float width=.003+.033*extent;
                    float lip=1.-smoothstep(width,width+.043,seam);
                    float gap=(1.-smoothstep(width*.18,width+.009,seam))*extent;
                    albedo*=1.-.80*lip*extent;
                    fissures+=gap*(.11+.58*interior)*(.22+.78*hist.x);
                }
                // Cool ends, a hot interior and a little reflected red in
                // the dark material beside the most incandescent clefts.
                float zone=edge*(.29+.71*edge)*(.42+.58*smoothstep(.14,.37,inner+.21*score+.16*hist.w+.28*coal));
                float localHeat=pow(max(0.,hist.x*.64+.36*age.w),2.);
                release=black*intensity*zone*(.47+.53*layer)*(.003+.67*fissures+
                        .051*score+.010*inner+.14*coal*localHeat*(.4+under))*
                        (1.-.59*frost*cap)*(1.-.42*age.y);
                albedo+=vec3(.14,.028,.011)*intensity*zone*interior*black*(.3+.7*tile.a);
                rough=mix(.66,.91,black)-.11*checks;
                glint=mix(.31,.075,black);
                ao*=.79+.30*depth;

                // Charred timber is a stack of broken charcoal plates, not a
                // uniform brown tube. Keep the end grain cooler and let only
                // the heat-facing underside open into auburn fissures.
                float plateA=.5+.5*sin(tex.x*31.+tex.y*17.+grain.r*8.3+crust.r*4.1);
                float plateB=.5+.5*sin(tex.x*73.-tex.y*29.+tile.a*10.7+carbon.b*6.9);
                float island=smoothstep(.30,.70,.57*plateA+.43*plateB);
                float charPlate=black*(.30+.70*island)*(end?.28:1.);
                vec3 charcoalDark=vec3(.018,.015,.013)+
                                   vec3(.030,.024,.020)*(.35+.65*grain.b);
                albedo=mix(albedo,charcoalDark,.49*charPlate);
                float terrace=smoothstep(.42,.64,depth)*(.41+.59*island);
                float calcined=smoothstep(.23,.72,.28*age.z+.27*age.w+.42*hist.y+.29*layer);
                albedo+=vec3(.223,.201,.176)*calcined*terrace*black*
                        (.37+.63*grain.b)*(1.-.91*cut)*(end?.18:1.);

                float cleftA=1.-smoothstep(.018,.095,
                    abs(fract(tex.x*4.7+tex.y*1.1+grain.r*.37)-.5));
                float cleftB=1.-smoothstep(.015,.083,
                    abs(fract(tex.y*6.1-tex.x*.7+crust.r*.51)-.5));
                float cleftGate=smoothstep(.20,.76,
                    .48*inner+.29*under+.23*contact+.18*coal+.16*hist.x);
                float hotCleft=max(cleftA,cleftB)*
                    smoothstep(.37,.84,.5+.5*sin(tex.x*19.+tex.y*13.+grain.a*4.)) *
                    cleftGate*interior*(.22+.78*intensity)*(end?.27:1.);
                vec3 auburn=vec3(.205,.031,.008)*(.63+.37*inner);
                albedo=mix(albedo,auburn,.42*hotCleft);
                // The returning inhale travels from hot interior to cooler
                // shoulders. A sustained full hold leaves a smaller steady
                // core. Release retreats along the same material coordinates.
                float reservoir=clamp(.65*hist.x+.64*hist.y+.45*age.z+.31*age.w,0.,1.);
                float reach=.12+.76*r+.15*texturePhase+.08*grain.r;
                float front=smoothstep(reach-.11,reach+.16,fuel.z);
                float aperture=max(cut,.69*under*smoothstep(.24,.54,tile.a+grain.a*.22));
                float seamHeat=(.57*hotCleft+.28*deep+.24*fissures+.93*aperture)*
                    (.34+.66*black)*edge*(end?.11:1.)*(1.-.58*frost*cap);
                float deepHeat=reservoir*(.092+.18*hist.x+.29*fuel.y+1.24*front+.44*blow);
                float banked=seat*deepHeat*(.57+.43*layer)*(1.-.56*age.y);
                release+=banked*seamHeat;
                // Diffuse red just inside the ash lips, plus a small amount
                // of bounce under the split when only coals remain.
                release+=banked*edge*black*(.013+.059*under+.027*inner)*
                         (.24+.76*texturePhase)*(end?.18:1.);
                albedo*=1.-.36*aperture*black;
                release+=hotCleft*(.018+.095*intensity)*(1.-.48*age.y);
                albedo+=vec3(.039,.015,.006)*front*reservoir*interior;

                // A few matte ash flakes break up the black plates without
                // whitening the hot cracks or the exposed, cooler end grain.
                float flakeField=.5+.5*sin(tex.x*91.+tex.y*67.+grain.r*19.+crust.b*13.);
                float ashFlake=smoothstep(.885,.985,flakeField)*
                    smoothstep(.24,.82,.66*frost+.34*layer+.12*depth)*
                    black*(1.-.58*hotCleft)*(end?.42:1.);
                albedo=mix(albedo,vec3(.205,.195,.181)*(.72+.38*grain.b),.34*ashFlake);
                rough=mix(rough,.94,.46*charPlate+.24*ashFlake);
                glint*=1.-.58*charPlate-.19*ashFlake;
            }
        }
        // Fractures expose hot fibres, interspersed with dark carbon
        // and a rim of ash. The brightness follows local heat as it cools.
        if(kind>=51&&kind<=58){
            vec2 rel=tex-.5;
            vec4 endGrain=texture(surfaceTex,vec3(tex.yx*1.72,0.));
            vec4 scar=texture(hearth,vec3(tex*1.1,0.));
            float rings=.5+.5*sin(length(rel)*115.+8.*carbon.r+3.*endGrain.r);
            float cleft=abs(sin(5.*atan(rel.y,rel.x+.00001)+2.4*endGrain.r+.9*scar.r));
            float inner=1.-smoothstep(.15,.55,length(rel));
            float vein=smoothstep(.22,.82,.39*rings+.63*carbon.a+.37*(1.-cleft));
            float splitHeat=clamp(.65*hist.x+.20*age.w+.35*hist.w+.35*blow,0.,1.);
            albedo=vec3(.195,.143,.095)*(.32+.73*carbon.r+.30*rings+.23*endGrain.r)*(1.-.56*vein);
            N=normalMap(N,1.71*(scar.gb-.5),posX,posY,UVX,UVY);
            release=(.11+.77*vein)*(.25+.75*inner)*(.23+.88*splitHeat)*splitHeat*pulse;
            rough=.87;
        }else if(!chip && broken.x>0.){
            float lip=smoothstep(.46,.93,broken.x);
            float crack=smoothstep(.82,.99,broken.x)*(.18+.82*cracks);
            albedo*=1.-.84*lip;
            release+=crack*(.24+.52*hist.w+.16*age.w)*hist.x*(1.-.54*broken.y);
        }
    }
    // Hide the cold skylight in crevices. The outer rock faces still see
    // the night sky. Newly uncovered cuts and glowing cracks stay luminous.
    float contact=.19+.81*shelter.r;
    float sky=(.44+.56*max(-.45,N.y))*(1.-.26*fuel.y);
    // Preserve a small amount of cool skylight in the shadowed faces. This
    // keeps the stone ring readable while firelight still dominates nearby.
    vec3 ambient=vec3(.278,.374,.512)*sky*(.23+.77*shelter.g)*contact;
    float broad=lampPower*(1.-.82*lightMix.w);
    vec3 L=lamp-p;
    float att=broad/(1.+3.7*dot(L,L));
    float direct=att*(.055+max(0.,dot(N,normalize(L))))*visible.w;
    float sheen=0.;
    // A rough microfacet lobe spreads reflections over granite. The
    // geometric normal also has to see the light, so a bump cannot shine
    // through the back of a rock. No reflected term lights a blocked facet.
    float a2=rough*rough;
    a2*=a2;
    float grazing=1.-clamp(dot(N,V),0.,1.);
    float fresnel=.042+.22*grazing*grazing*grazing*grazing*grazing;
    for(int j=0;j<3;j++){
        vec3 delta=fireSpots[j].xyz-p;
        float d2=max(dot(delta,delta),.0025);
        vec3 dir=delta*inversesqrt(d2);
        float face=max(0.,dot(dir,N))*smoothstep(-.21,.17,dot(dir,n));
        float incident=fireSpots[j].w*visible[j]/(1.+3.7*d2);
        direct+=incident*face;
        float nh=max(0.,dot(N,normalize(dir+V)));
        float den=1.-nh*nh*(1.-a2);
        sheen+=incident*face*a2/max(.0015,den*den);
    }
    float power=broad+lightMix.z;
    float scale=2.78/(1.+.39*lightMix.z);
    // One bounce from lit surfaces. Light returned by split timber has a
    // warmer tint than light returned by grey rock. Keep it in the umbra.
    vec3 reflected=mix(vec3(1.,.512,.227),vec3(1.,.348,.107),shelter.a)*
                   (indirect*scale*power*3.48*(.71+.29*contact));
    vec3 light=vec3(1.,.565,.258)*direct*scale*open;
    vec3 glints=vec3(1.,.736,.452)*min(.32,sheen*fresnel*glint*.89)*open;
    // Coals continue illuminating the underside of the timber after
    // the tall flame disappears. No view-dependent front fill.
    float bedPower=(.23+.46*fuel.x+.32*fire.y+.53*blow+.12*fuel.y+.47*fuel.z)*(1.-.23*gatherSoft.y);
    float bank=shelter.b*bedPower*5.7;
    if(bounceGain>0.){
        float incoming=textureLod(emberField,.5+(p.xz+.028*N.xz)/2.56,0.).r;
        vec3 fromBed=normalize(vec3(-.43*p.x,.039-p.y,-.43*p.z)+vec3(.001,.002,.001));
        float cosine=max(0.,dot(N,fromBed));
        float nearBed=1.-smoothstep(.085,.45,p.y);
        bank+=incoming*(.22+1.45*cosine)*nearBed*bounceGain*(2.86-1.11*lightMix.y);
    }
    reflected+=vec3(1.,.322,.066)*bank;
    // The broken silhouette of the ring catches light on its inside edge.
    // Even in the shade, retain the relief of the cool outer facets.
    float falloff=kind==0?1.-.54*smoothstep(.33,.90,r):1.;
    vec3 color=albedo*(ambient*ao+falloff*(reflected*ao+light*(.77+.23*ao)))+glints;
    // Roll the hottest surfaces gently into the face buffer's 8-bit range.
    color-=max(vec3(0.),color-.54)*.35;
    // A small red return remains visible on the underside of the
    // kindling in shadow. Keep the cooler end grain in silhouette.
    if(kind>0 && kind<=18){
        float undercut=(1.-smoothstep(-.47,.59,N.y))*(1.-smoothstep(.19,.51,r));
        color+=vec3(.18,.044,.009)*undercut*bedPower*(.38+.62*ao);
    }
    C=vec4(color+glow(release),1.);
}
)GLSL";
struct Shore{
    // At the normal seat a pixel covers ~0.05 degrees at the center.
    static constexpr int W=1152,H=688;
    WorldLayer pass;
    GLuint buffer=0,indices=0,array=0,fb=0,planes[2]={},granite=0,soil[2]={};
    GLint history=-1,weather=-1,lamp=-1,power=-1;
    GLint jointLoc=-1,moveLoc=-1,rotateLoc=-1,flakeLoc=-1,turnLoc=-1;
    GLint cropLoc=-1;
    float rect[4]={0,0,1,1};
    GLuint chunks=0;
    int count=0;
    bool enabled=true;
    Combustion wood;
    WoodMotion motion;
    GustCinders cinders;
    const float *thermal() const { return wood.lobes; }
    void advance(const Picture &s){
        wood.step(s.liveSeconds,s.fuel[0],s.fire[1],s.fire[2],s.impact[2],s.impact[3],s.coalFade,s.quench,
                  s.campFacing[0],s.campFacing[1]);
        motion.step(wood,s.liveSeconds,s.fuel[1]);
        cinders.step(s.liveSeconds,s.air,s.impact,s.campFacing,motion.sources);
    }
    void create(){
        pass.create(SHORE_VS,SHORE_FS);
        if(!pass.id)return;
        history=glGetUniformLocation(pass.id,"thermal[0]");
        weather=glGetUniformLocation(pass.id,"weathering[0]");
        lamp=glGetUniformLocation(pass.id,"lamp");
        power=glGetUniformLocation(pass.id,"lampPower");
        jointLoc=glGetUniformLocation(pass.id,"joints[0]");
        moveLoc=glGetUniformLocation(pass.id,"movePiece[0]");
        rotateLoc=glGetUniformLocation(pass.id,"rotatePiece[0]");
        cropLoc=glGetUniformLocation(pass.id,"pitRect");
        flakeLoc=glGetUniformLocation(pass.id,"flake[0]");
        turnLoc=glGetUniformLocation(pass.id,"turn[0]");
        glUniform3fv(glGetUniformLocation(pass.id,"endA[0]"),8,WoodMotion::endpointA[0]);
        glUniform3fv(glGetUniformLocation(pass.id,"endB[0]"),8,WoodMotion::endpointB[0]);
        glUniform1i(glGetUniformLocation(pass.id,"granite"),10);
        std::vector<float> verts;
        std::vector<uint32_t> faces;
        auto load=[&](const unsigned char *a,const unsigned char *b){
            size_t bytes=uintptr_t(b)-uintptr_t(a);
            if(bytes<8)return false;
            uint32_t nv,ni;
            memcpy(&nv,a,4);memcpy(&ni,a+4,4);
            if(!nv||!ni||ni%3||nv>200000||ni>650000||bytes!=8+nv*48+ni*4)return false;
            uint32_t first=verts.size()/12;
            size_t next=faces.size();
            verts.resize(verts.size()+nv*12);
            memcpy(verts.data()+first*12,a+8,nv*48);
            faces.resize(next+ni);
            memcpy(faces.data()+next,a+8+nv*48,ni*4);
            for(size_t i=next;i<faces.size();++i){
                if(faces[i]>=nv)return false;
                faces[i]+=first;
            }
            return true;
        };
        if(!load(stillfield_bank,stillfield_bank_end))return;
        size_t first=verts.size()/12;
        if(!load(stillfield_timber,stillfield_timber_end))return;
        std::vector<float> chunk(verts.size()/3,0.f);
        if(!FractureMesh::build(verts,faces,chunk,first)){
            __android_log_print(ANDROID_LOG_ERROR,TAG,"Timber partition failed");return;
        }
        motion.init(verts.data()+12*first,int(verts.size()/12-first),chunk.data()+4*first);
        __android_log_print(ANDROID_LOG_INFO,TAG,"Fracture mesh ready, 24 pieces, %d triangles",int(faces.size()/3));
        // Six closed, 21-vertex bark shells per log in wood149.bin. Keep
        // the original vertex order so the ray-field lookup remains valid.
        int seen[8]={};
        for(size_t i=first;i<verts.size()/12;i++){
            int id=int(verts[12*i+8])-31;
            if(id<0||id>=8)continue;
            int part=seen[id]++/21;
            if(part>=6)return;
            int k=id*6+part;
            for(int j=0;j<3;j++)chunk[4*i+j]=motion.falling[k][j];
            chunk[4*i+3]=float(motion.segment[k]*64+k);
        }
        for(int n:seen)if(n!=6*21)return;
        GLint prev; glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&prev);
        glGenFramebuffers(1,&fb);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb);
        glGenTextures(2,planes);
        for(int i=0;i<2;++i){
            glActiveTexture(GL_TEXTURE8+i);glBindTexture(GL_TEXTURE_2D,planes[i]);
            glTexStorage2D(GL_TEXTURE_2D,1,i?GL_DEPTH_COMPONENT24:GL_RGBA8,W,H);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,i?GL_NEAREST:GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,i?GL_NEAREST:GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,i?GL_DEPTH_ATTACHMENT:GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,planes[i],0);
        }
        bool ok=glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,prev);glActiveTexture(GL_TEXTURE0);
        if(!ok)return;
        glGenTextures(1,&granite);glActiveTexture(GL_TEXTURE10);glBindTexture(GL_TEXTURE_2D_ARRAY,granite);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY,12,GL_RGBA8,2048,2048,2);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,0,0,2048,2048,2,GL_RGBA,GL_UNSIGNED_BYTE,stillfield_granite);
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glGenTextures(2,soil);
        for(int i=0;i<2;++i){
            glActiveTexture(GL_TEXTURE11+i);glBindTexture(GL_TEXTURE_2D,soil[i]);
            glTexStorage2D(GL_TEXTURE_2D,12,GL_RGBA8,2048,2048);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,2048,2048,GL_RGBA,GL_UNSIGNED_BYTE,stillfield_soil+i*2048*2048*4);
            glGenerateMipmap(GL_TEXTURE_2D);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        }
        glActiveTexture(GL_TEXTURE0);
        glGenVertexArrays(1,&array);glBindVertexArray(array);
        glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,verts.size()*sizeof(float),verts.data(),GL_STATIC_DRAW);
        glGenBuffers(1,&indices);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,indices);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,faces.size()*sizeof(uint32_t),faces.data(),GL_STATIC_DRAW);
        for(int i=0;i<4;i++){
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i,i==3?4:i==2?2:3,GL_FLOAT,GL_FALSE,48,(const void*)(uintptr_t(i==3?32:i*12)));
        }
        glGenBuffers(1,&chunks);glBindBuffer(GL_ARRAY_BUFFER,chunks);
        glBufferData(GL_ARRAY_BUFFER,chunk.size()*sizeof(float),chunk.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(4);glVertexAttribPointer(4,4,GL_FLOAT,GL_FALSE,16,nullptr);
        glBindBuffer(GL_ARRAY_BUFFER,0);glBindVertexArray(vao);
        if(glGetError()==GL_NO_ERROR)count=int(faces.size());
    }
    void framePit(const XrPosef&e,const XrFovf&f){
        const auto &q=e.orientation;
        const float left=std::tan(f.angleLeft),bottom=std::tan(f.angleDown);
        const float width=std::tan(f.angleRight)-left,height=std::tan(f.angleUp)-bottom;
        float xmin=1,xmax=0,ymin=1,ymax=0;
        // A single box wastes horizontal resolution on its empty near
        // corners. Enclose ground chips, granite and timber in separate
        // circumscribed 16-gons, including a margin for moving pieces.
        constexpr float radius[6]={1.266f,1.266f,.955f,.955f,.78f,.78f};
        constexpr float ringHeight[6]={-.06f,.078f,-.04f,.269f,-.05f,.52f};
        constexpr float ring[16]={1,.9238795f,.7071068f,.3826834f,0,-.3826834f,-.7071068f,-.9238795f,
                                   -1,-.9238795f,-.7071068f,-.3826834f,0,.3826834f,.7071068f,.9238795f};
        for(int i=0;i<96;i++){
            float x=radius[i/16]*ring[i%16]-e.position.x;
            float y=ringHeight[i/16]-e.position.y-.77f;
            float z=radius[i/16]*ring[(i+4)%16]-e.position.z-2.24f;
            // Inverse eye rotation, the same as the vertex shader.
            float tx=2*(q.z*y-q.y*z),ty=2*(q.x*z-q.z*x),tz=2*(q.y*x-q.x*y);
            float depth=-(z+q.w*tz+q.y*tx-q.x*ty);
            if(depth<=.031f){xmin=ymin=0;xmax=ymax=1;break;}
            float u=((x+q.w*tx+q.z*ty-q.y*tz)/depth-left)/width;
            float v=((y+q.w*ty+q.x*tz-q.z*tx)/depth-bottom)/height;
            xmin=std::min(xmin,u);xmax=std::max(xmax,u);
            ymin=std::min(ymin,v);ymax=std::max(ymax,v);
        }
        auto extent=[](float a,float b,float minimum,float& origin,float& size){
            a=std::clamp(a-.012f,0.f,1.f);b=std::clamp(b+.012f,0.f,1.f);
            size=std::max(minimum,b-a);
            origin=std::clamp(.5f*(a+b-size),0.f,1.f-size);
        };
        extent(xmin,xmax,.565f,rect[0],rect[2]);
        extent(ymin,ymax,.335f,rect[1],rect[3]);
    }
    void draw(const Picture&s,const XrPosef&e,const XrFovf&f,int w,int h){
        GLint prev;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&prev);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb);glViewport(0,0,W,H);
        const GLfloat empty[4]={},farPlane=1.f;
        glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);
        glClearBufferfv(GL_COLOR,0,empty);glClearBufferfv(GL_DEPTH,0,&farPlane);
        glActiveTexture(GL_TEXTURE10);glBindTexture(GL_TEXTURE_2D_ARRAY,granite);
        for(int i=0;i<2;i++){glActiveTexture(GL_TEXTURE11+i);glBindTexture(GL_TEXTURE_2D,soil[i]);}
        pass.set(s,e,f);glUniform4fv(history,24,&wood.parts[0][0]);
        framePit(e,f);glUniform4fv(cropLoc,1,rect);
        glUniform4fv(jointLoc,8,motion.joints[0]);
        glUniform4fv(moveLoc,24,motion.offset[0]);
        glUniform4fv(rotateLoc,24,motion.rotation[0]);
        glUniform4fv(flakeLoc,48,motion.falling[0]);
        glUniform4fv(turnLoc,48,motion.spin[0]);
        GLfloat aging[24][4];
        for(int i=0;i<24;i++){
            aging[i][0]=wood.ash[i];aging[i][1]=wood.fuelLoss[i];
            aging[i][2]=std::max(wood.fissure[i],wood.scorch[i]);
            aging[i][3]=wood.primed[i];
        }
        glUniform4fv(weather,24,&aging[0][0]);
        glUniform3f(lamp,.14f*s.air[2],.32f-.17f*s.quench,.065f+.12f*s.air[3]);
        float t=s.liveSeconds;
        float brightness=(.66f+.61f*s.fuel[0]+.24f*s.fire[3]+.44f*s.fire[2]+.28f*s.fire[1]-.17f*s.fire[0]
          +.083f*std::sin(2.61f*t+1.83f*std::sin(1.9f*t))+.057f*std::sin(5.41f*t+2.18f))*(1-.78f*s.coalFade)+.25f*s.fuel[2];
        glUniform1f(power,brightness*(1-.82f*s.quench));
        glBindVertexArray(array);glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_INT,nullptr);glBindVertexArray(vao);
        glDisable(GL_DEPTH_TEST);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,prev);glViewport(s.viewportX,s.viewportY,w,h);
        for(int i=0;i<2;i++){glActiveTexture(GL_TEXTURE8+i);glBindTexture(GL_TEXTURE_2D,planes[i]);}
        glActiveTexture(GL_TEXTURE0);
    }
    void clear(){
        if(fb)glDeleteFramebuffers(1,&fb);
        glDeleteTextures(2,planes);fb=planes[0]=planes[1]=0;wood=Combustion{};
        glDeleteTextures(1,&granite);glDeleteTextures(2,soil);granite=soil[0]=soil[1]=0;
        pass.clear();
        if(buffer)glDeleteBuffers(1,&buffer);
        if(chunks)glDeleteBuffers(1,&chunks);
        chunks=0;motion=WoodMotion{};cinders.reset();
        if(indices)glDeleteBuffers(1,&indices);
        if(array)glDeleteVertexArrays(1,&array);
        array=buffer=indices=count=0;
    }
};
