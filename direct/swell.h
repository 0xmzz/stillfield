#pragma once
// A single world-fixed mesh for both eyes. Vertex samples move the water
// before projection so a steep crest can genuinely hide the following one.
extern "C" const unsigned char stillfield_swell152[],stillfield_spindrift154[];
constexpr const char* SWELL_VS=R"GLSL(#version 300 es
precision highp float;
layout(location=0) in vec2 node;
uniform vec3 eyePos;
uniform vec4 eyeQuat,bounds;
uniform highp sampler2DArray sea;
uniform vec4 cycle;
uniform float seconds;
out vec3 world;
out vec4 swell;
out vec2 gradient;
out vec3 surf;
uniform vec4 roller;
vec4 field(vec2 q){
    return mix(textureLod(sea,vec3(q,cycle.x),0.),
               textureLod(sea,vec3(q,cycle.y),0.),cycle.z);
}
void main(){
    vec2 g=vec2(.79*node.x-.145*node.y,min(.0,node.y-.39));
    float edge=length(g)-2.91+.204*sin(1.71*node.x+.73*node.y)+.118*sin(2.61*node.y-3.13*node.x);
    float openSea=smoothstep(.6,10.8,edge);
    float t=seconds;
    vec2 phase=vec2(dot(node,vec2(.159,.512))-2.28*t,
                    dot(node,vec2(-.343,.655))-2.68*t+1.49);
    vec4 shape=field(node/48.);
    // A sheltered shelf separates the small timed breakers from the squall.
    float exposed=smoothstep(3.2,17.4,edge);
    float amp=mix(.105,.61,openSea)+exposed*(.52+.58*cycle.w);
    float swellH=dot(sin(phase),vec2(.123,.078));
    gradient=vec2(.159,.512)*(.123*cos(phase.x))+vec2(-.343,.655)*(.078*cos(phase.y));
    float wave=(shape.r-.5)*1.35+swellH;
    // Shoaling begins several metres offshore. Compress the leading face
    // and pitch the lip towards shore. The shoreline bends around the spit
    // while the front is still almost straight out at sea.
    float level=-.026-.105*smoothstep(-.57,1.81,edge)-.187*openSea;
    float high=amp*wave;
    vec2 chop=(shape.gb-.5)*(-.51*amp);
    vec2 outwards=vec2(.79*g.x,g.y-.145*g.x)/max(.3,length(g));
    float reach=length(g)-2.91;
    float skew=roller.w*clamp(node.x,-4.,4.)+.11*sin(node.x*2.35+node.y*1.14)+
               .068*sin(node.x*5.2-node.y*1.8)+.065*wave;
    float dist=reach+.28*(edge-reach)+skew-roller.x;
    float sharp=dist<0.?2.68:1.75;
    float crest=exp2(-1.45*dist*dist*sharp*sharp);
    // Short cross swells interrupt the breaking line. The irregularities
    // travel along it instead of rising in lockstep across the entire bay.
    float line=node.x+.43*node.y;
    float ragged=sin(line*4.8+.65*t)+.52*sin(line*8.95-t*1.35)+.25*sin(line*12.7+node.y*4.1);
    float ridge=.68*roller.y*crest*clamp(.77+.24*wave+.15*sin(node.x*3.4+node.y*1.69)
                                  +.14*ragged+.34*(shape.g-.5),.38,1.15);
    high+=ridge;
    float v=clamp(-2.*dist*sharp*sharp*ridge,-.86,1.34);
    gradient+=outwards*v/max(.14,amp);
    chop-=outwards*ridge*(.15+.30*roller.z);
    // An airy tongue rolls off the lip and spreads into broken white water.
    float lip=dist+.095+.071*ragged;
    float spill=.82*roller.z*exp2(-8.4*lip*lip)*clamp(.84+.27*ragged+.44*wave,.19,1.06);
    surf=vec3(spill,ridge,dist*roller.z);
    float sheet=1.-smoothstep(-.04,.68,edge);
    level=mix(level,-.014-.028*edge,sheet);
    high=mix(high,high*.35,sheet);
    world=vec3(node.x+chop.x,level+high,node.y+chop.y);
    vec3 rel=world-eyePos-vec3(0.,.77,2.24);
    swell=vec4(edge,amp,wave,exposed);
    vec3 q=rel+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,rel)+eyeQuat.w*rel);
    float z=-q.z;
    vec2 clip=(2.*q.xy-z*(bounds.yw+bounds.xz))/(bounds.yw-bounds.xz);
    gl_Position=vec4(clip,z-.036,z);
})GLSL";
constexpr const char* SWELL_FS=R"GLSL(#version 300 es
precision highp float;
precision highp int;
in vec3 world;
in vec4 swell;
in vec2 gradient;
in vec3 surf;
uniform vec4 wash;
uniform highp sampler2D froth;
out vec4 C;
uniform vec3 eyePos;
uniform float seconds;
uniform vec4 cycle;
uniform highp sampler2DArray sea;
uniform highp sampler2D deepSky,lakeTex;
)GLSL"
#include "offshore155.glsl.inc"
R"GLSL(
void main(){
    if(swell.x<wash.x-.39)discard;
    vec3 toSurface=world-eyePos-vec3(0.,.77,2.24);
    float dist=length(toSurface);
    vec3 D=toSurface/dist;
    vec2 st=world.xz/48.;
    // Anisotropic grazing views need a much larger footprint. Let short
    // crests merge gradually rather than aliasing into bright stripes.
    float lod=clamp(log2(max(.9,.0026*dist*dist)),0.,5.);
    vec4 shape=mix(textureLod(sea,vec3(st,cycle.x),lod),
                   textureLod(sea,vec3(st,cycle.y),lod),cycle.z);
    vec2 fineUV=world.xz*vec2(.142,.217)-vec2(.027,.172)*seconds;
    vec4 chop=textureLod(weatherMap,vec3(fineUV,0.),lod+1.12);
    // Use the cellular detail tile instead of the second wind-chop
    // fetch on the beach. Pull foam ashore, then stretch it seaward.
    float shoal=1.-smoothstep(.82,2.38,swell.x);
    vec4 micro;
    if(swell.x<2.38){
        vec2 radial=world.xz/max(length(world.xz),.1);
        vec2 flow=radial*(.47*wash.x+.12*surf.z+.17*wash.w-.98*surf.y);
        vec2 foamUV=mat2(.93,.368,-.368,.93)*(world.xz-flow)*vec2(.69,.49);
        foamUV+=.175*(chop.rg-.5)+.043*vec2(sin(seconds*.87+world.z),cos(.74*seconds+world.x));
        micro=textureLod(froth,foamUV,clamp(log2(max(.99,.33*dist)),0.,4.));
    }else{
        micro=textureLod(weatherMap,vec3(mat2(.80,-.60,.60,.80)*world.xz*.672-
                         vec2(.072,.164)*seconds,0.),lod+2.7);
    }
    vec2 n=((shape.gb-.5)*1.88+gradient)*swell.y;
    n+=((chop.rg-.5)*.572+(micro.rg-.5)*.412)*mix(.48,.98+.29*cycle.w,swell.w);
    vec3 N=normalize(vec3(-n.x,1.,-n.y));
    vec3 R=reflect(D,N);
    // Glints are broad reflections of the actual sky and shoreline.
    // Back slopes see mostly dark neighbouring waves.
    float f=clamp(1.+dot(N,D),.0,1.);
    float spec=.074+.765*f*f*f*f*f;
    float openSky=smoothstep(-.048,.097,R.y);
    vec2 lookup=.5+.4875*R.xz*inversesqrt(1.+max(0.,R.y));
    vec3 env=textureLod(lakeTex,lookup,4.84).rgb;
    float nearCliff=smoothstep(.15,.83,R.z);
    // Distort the same bank with the local wave normal. Land still occludes it.
    if(R.y>-.035 && R.y<.308&&dist>3.){
        vec3 bank=offshoreSky(env,R,chop.rg-.5,2.7);
        env=mix(env,bank,smoothstep(3.,4.7,dist));
    }
    if(nearCliff>.01||R.y<.14){
        vec2 uv=vec2(.5+atan(R.x,-R.z)*.15915494,.5-asin(clamp(R.y,-.68,.7))*.63661977);
        vec4 shore=textureLod(deepSky,uv,4.);
        env=mix(shore.rgb,env,shore.a);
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
    float alpha=1.;
    if(swell.x<2.38){
        float clumps=micro.a-.50;
        float bubbles=micro.b;
        float fingers=.137*curl+.22*clumps+.065*(chop.r-.5)+.083*swell.z;
        float fringe=swell.x-wash.x+fingers;
        float shallow=1.-smoothstep(.03,1.36,swell.x);
        float current=surf.x*(.80+.88*clumps+.34*curl);
        float rimWidth=.055+.13*wash.y+.061*wash.w;
        float lip=(1.-smoothstep(.02,rimWidth,abs(fringe-.031)))*(.26+.63*wash.y);
        float white=wash.y*(1.-smoothstep(.12,1.02,fringe))*(.60+.56*clumps);
        float streak=wash.w*smoothstep(.45,.87,micro.a+.16*curl)*.56;
        // Whitewater covers the spilling lip first. Thin bubble walls and
        // small clear windows are left as the sheet retreats over the stones.
        float broken=smoothstep(.28,.90,bubbles+.27*clumps+.15*curl);
        float raft=clamp((current+lip+white+streak)*(.26+1.08*broken),0.,.94);
        float thin=smoothstep(-.034,.31,fringe);
        alpha=mix(1.,smoothstep(-.047,.048,fringe)*(.23+.77*thin),shoal);
        alpha=max(alpha,raft*smoothstep(-.09,.02,fringe));
        color+=vec3(.010,.10,.118)*surf.y*(.66+.6*highLight);
        color+=vec3(.046,.065,.09)*shallow*wash.w*spec;
        cap=mix(cap,max(raft,cap*.31),shoal);
        highLight+=.14*surf.x+.09*wash.y*shallow;
    }
    color=mix(color,vec3(.432,.531,.636)*highLight,clamp(cap,.0,.93));
    // Atmospheric scattering hides individual far ripples, leaving
    // animated silhouettes all the way to the distant ridge.
    // The light under the rain is most visible between the dark crests.
    float toward=dot(D.xz,vec2(squall.x,-squall.y));
    color+=vec3(.054,.075,.122)*squall.z*smoothstep(.949,.999,toward)*
           (.18+1.3*spec)*openSky*swell.w;
    float haze=smoothstep(16.,74.,dist);
    color=mix(color,vec3(.078,.096,.129),haze*.83);
    alpha*=1.-smoothstep(80.,178.,dist);
    C=vec4(color*alpha,alpha);
})GLSL";

struct Swell {
    WorldLayer pass;
    GLuint map=0,frame=0,depth=0,color=0,grid=0,coords=0,indices=0;
    GLint cycle=-1,washLoc=-1,rollerLoc=-1,squallLoc=-1;
    GLuint foam=0;
    GLsizei count=0;
    int W=1408,H=1152;
    void create(bool compact){
        W=compact?1012:1408;
        H=compact?828:1152;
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
        glGenTextures(1,&color);glBindTexture(GL_TEXTURE_2D,color);
        glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,W,H);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        for(GLenum k:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T})glTexParameteri(GL_TEXTURE_2D,k,GL_CLAMP_TO_EDGE);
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
        constexpr int rays=208,rings=121;
        std::vector<float> p;
        std::vector<uint16_t> faces;
        for(int i=0;i<rings;i++){
            float r=1.64f*std::exp(.03994f*i);
            for(int j=0;j<rays;j++){
                float az=j*(6.28318530718f/rays);
                p.push_back(r*std::sin(az));p.push_back(r*std::cos(az));
            }
        }
        for(int i=0;i<rings-1;i++){
            for(int j=0;j<=rays;j++){
                int k=i*rays+j%rays;
                faces.push_back(uint16_t(k));faces.push_back(uint16_t(k+rays));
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
        __android_log_print(ANDROID_LOG_INFO,TAG,"3D sea ready, timed shore break, %d indices",count);
    }
    void draw(const Picture&s,const XrPosef&e,const XrFovf&f,int w,int h,float storm,const ShoreBreak &front,const OffshoreCell &cell){
        GLint prev;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&prev);
        glBindFramebuffer(GL_FRAMEBUFFER,frame);glViewport(0,0,W,H);
        glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDepthFunc(GL_LESS);
        const GLfloat empty[4]={},farPlane=1.f;
        glClearBufferfv(GL_COLOR,0,empty);glClearBufferfv(GL_DEPTH,0,&farPlane);
        glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,foam);
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D_ARRAY,map);
        pass.set(s,e,f);
        glUniform4fv(squallLoc,1,cell.state);
        glUniform4fv(rollerLoc,1,front.roller);glUniform4fv(washLoc,1,front.wash);
        float k=8.f*std::fmod(std::max(0.f,s.liveSeconds),16.f);
        glUniform4f(cycle,std::floor(k),std::fmod(std::floor(k)+1.f,128.f),k-std::floor(k),storm);
        glBindVertexArray(grid);glEnable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
        glDrawElements(GL_TRIANGLE_STRIP,count,GL_UNSIGNED_SHORT,nullptr);
        glDisable(GL_PRIMITIVE_RESTART_FIXED_INDEX);glBindVertexArray(vao);
        const GLenum unused=GL_DEPTH_ATTACHMENT;
        glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&unused);
        glDisable(GL_DEPTH_TEST);glBindFramebuffer(GL_FRAMEBUFFER,prev);glViewport(0,0,w,h);
        glBindTexture(GL_TEXTURE_2D,color);glActiveTexture(GL_TEXTURE0);
    }
    void clear(){
        pass.clear();glDeleteTextures(1,&foam);foam=0;glDeleteTextures(1,&map);glDeleteTextures(1,&color);
        glDeleteFramebuffers(1,&frame);glDeleteRenderbuffers(1,&depth);
        glDeleteVertexArrays(1,&grid);glDeleteBuffers(1,&coords);glDeleteBuffers(1,&indices);
        count=0;map=frame=depth=color=grid=coords=indices=0;
    }
};
