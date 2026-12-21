#pragma once
// The passing shower occupies a wedge of sea beyond the first break.
// Soft, swept drops are projected through the real eye pose. The coast FBO
// rejects them against the same rock and wave depths, before the dry hearth.
constexpr const char* RAIN_VS=R"GLSL(#version 300 es
precision highp float;
precision highp int;
uniform vec3 eyePos;
uniform vec4 eyeQuat,bounds;
uniform float seconds;
uniform vec4 shower; // wind slope, strength, cloud light, inverse render width
out vec2 uvDrop;
out float brightness;
uint hashRain(uint a){
    a^=a>>16u;a*=0x7feb352du;a^=a>>15u;a*=0x846ca68bu;return a^(a>>16u);
}
float randRain(uint a){return float(hashRain(a)>>9u)*(1./8388608.);}
void main(){
    uint id=uint(gl_InstanceID)*5u;
    float seed=randRain(id+1u),f=randRain(id+2u);
    float depth=6.9+f*(12.+11.*f);
    float rangeY=2.2+depth*.39;
    float velocity=5.1+2.55*randRain(id+3u);
    float h=rangeY*fract(seed-velocity*seconds/rangeY)-.83;
    float across=(randRain(id+4u)-.40)*1.83;
    // The projected foot stays fixed along each path. The wind has
    // metre-scale structure so adjacent drops don't march in unison.
    float slope=shower.x+.049*sin(1.47*depth+seconds*.83+across*4.3);
    vec3 fall=vec3(slope,-1.,.092);
    vec3 p=vec3(across*depth,0.,2.24-depth)-fall*h;
    vec3 rel=p-(eyePos+vec3(0.,.77,2.24));
    float distance2=dot(rel,rel);
    float dy=rel.y*inversesqrt(max(.01,distance2));
    float gust=.54+.29*sin(7.*across+depth*.38-.62*seconds)+.17*sin(1.77*depth+seconds*.93);
    float life=smoothstep(-.72,.18,h)*(1.-smoothstep(rangeY-1.6,rangeY-.83,h));
    life*=1.-smoothstep(.275,.45,dy);
    life*=smoothstep(-.73,-.42,across)*(1.-smoothstep(.68,1.08,across));
    float sparkle=randRain(id+5u);
    brightness=life*(.071+.289*sparkle*sparkle)*(.22+.78*gust)*
               shower.y*(1.14-.54*f)*(.81+.44*shower.z);
    // Vary exposure length. Taper the ends at subpixel width instead of
    // randomising visibility per frame. Same falling axis in both eyes.
    vec3 right=normalize(cross(fall,rel));
    int k=gl_VertexID;
    uvDrop=vec2(k==0||k==2?-1.:1.,k<2?-1.:1.);
    float width=clamp(sqrt(distance2)*shower.w*2.08,.005,.056);
    rel+=right*(uvDrop.x*width)+fall*(uvDrop.y*velocity*(.0048+.0058*sparkle));
    vec3 q=rel+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,rel)+eyeQuat.w*rel);
    float z=-q.z;
    vec2 clip=(2.*q.xy-z*(bounds.yw+bounds.xz))/(bounds.yw-bounds.xz);
    gl_Position=vec4(clip,z-.036,z);
})GLSL";
constexpr const char* RAIN_FS=R"GLSL(#version 300 es
precision highp float;
in vec2 uvDrop;
in float brightness;
out vec4 C;
void main(){
    float side=max(0.,1.-abs(uvDrop.x));
    float a=brightness*side*(1.-uvDrop.y*uvDrop.y);
    C=vec4(vec3(.421,.537,.704)*a,a);
})GLSL";

struct SeaRain {
    WorldLayer pass;
    GLint params=-1;
    void create(){
        pass.create(RAIN_VS,RAIN_FS);
        if(pass.id) params=glGetUniformLocation(pass.id,"shower");
        __android_log_print(ANDROID_LOG_INFO,TAG,"Sea rain depth pass %s",params>=0?"ready":"unavailable");
    }
    void draw(const Picture&s,const XrPosef&e,const XrFovf&f,int w,const OffshoreCell&cell,float rough,bool compact){
        if(!pass.id||params<0)return;
        float t=s.liveSeconds;
        float gust=.5f+.5f*std::sin(.203f*t+.86f*std::sin(.063f*t));
        pass.set(s,e,f);
        glUniform4f(params,.224f+.068f*std::sin(.256f*t),.68f+.49f*gust+.18f*rough,cell.state[2],1.f/w);
        glDepthMask(GL_FALSE);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,compact?2400:4200);
        glDepthMask(GL_TRUE);
    }
};
