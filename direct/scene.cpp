#include "bridge.h"
#include <GLES3/gl31.h>
#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include "skies.h"
#include "atmosphere.h"
#include "lotus.h"
#include "campfire.h"
#include "camp_tracker.h"
#include <string>
extern "C" const unsigned char stillfield_fire_tiles[];
extern "C" const unsigned char stillfield_hearth[];

namespace still {
namespace {
constexpr const char *TAG = "StillfieldScene";

GLuint prog = 0, vao = 0, lakeTex = 0, hudTex = 0;
bool ready = false, srgbFB = false;
GLint ut = -1, uf = -1, ul = -1, us = -1, ur = -1, uw = -1, up = -1, ux = -1, un = -1, ud = -1, uu = -1,
      udn = -1, udd = -1, ucx = -1, ucy = -1, ushowHud = -1;
GLint uLake = -1, uHud = -1, uqx = -1, upx = -1, uDrop = -1, uSrgb = -1;
// x sound envelope, y cadence only while moving, z integrated sound, w restart.
struct Motion {
  GLint breath=-1, drift=-1;
  void bind(GLuint id){
    breath=glGetUniformLocation(id,"breath");
    drift=glGetUniformLocation(id,"drift");
  }
  void set(const Picture &s)const{
    glUniform4f(breath,s.energy,s.rate*s.energy,s.depth,s.bloom);
    glUniform1f(drift,s.drift);
  }
} lakeMotion;
const char *VS = R"GLSL(#version 300 es
precision highp float; out vec2 uv;
void main(){ vec2 p=vec2(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.); uv=p*.5+.5; gl_Position=vec4(p,0.,1.); })GLSL";
const char *FS = R"GLSL(#version 300 es
precision highp float;
in vec2 uv;
layout(location=0) out vec4 C;
uniform float t,fill,level,still,ret,warm,pan,lift,drop,leftF,rightF,upF,downF,cursorX,cursorY;
uniform vec4 breath;
uniform float drift;
uniform vec4 eyeQuat;
uniform vec3 eyePos;
uniform sampler2D lakeTex,hudTex;
uniform int night,showHud,srgb;
float hash(vec2 p) {
    vec3 q=fract(p.xyx*vec3(.1031,.1030,.0973));
    q+=dot(q,q.yzx+33.33);
    return fract((q.x+q.y)*q.z);
}
vec3 sky(vec3 d) {
      float motion=breath.x;
      float az=atan(d.x,-d.z),el=asin(clamp(d.y,-1.,1.));
      float sea=-el-.066;
      float w=smoothstep(.002,.026,sea);
      float s=sin(az*12.+sea*225.+t*.8)+.53*sin(az*32.-sea*430.+t*.7);
      float wave=s*min(.007,max(sea*.08,0.));
      // Spend more of the panorama's pixels near the forward view. The
      // smooth longitude warp still meets at the rear without a seam.
      vec2 uv=vec2(1.-abs(mod(1.5-(az+.28*sin(az))/3.141593,2.)-1.),.447+1.28*(el+.065)+wave*.32);
      vec3 tex=texture(lakeTex,vec2(uv.x,1.-uv.y)).rgb;
      vec3 base=mix(vec3(.015,.03,.075),vec3(.078,.166,.216),exp(-5.*abs(el+.04)));
      vec3 rgb=mix(base,tex,(1.-smoothstep(.26,.465,el))*smoothstep(-.49,-.29,el));
      float a=az+wave*1.35;
      float h=mix(el,-el-.125+wave*1.4,w);
      float bend=a*4.+t*.042+pan*.29;
      float fold=a+.038*sin(3.*bend)+.038*sin(bend*1.5+t*.035)+t*.009;
      float low=.187+.068*sin(bend)+.056*sin(bend*2.-t*.056)+.025*sin(3.0*bend)+.034*motion+.064*breath.z;
      float y=h-low-.048*still-.092*ret;
      float fine=.71+.11*sin(213.*fold)+.09*sin(388.*fold)+.09*sin(91.*fold);
      float soft=.70+.30*cos(fold*22.-t*.075);
      float veil=exp(-abs(y)*5.5)*smoothstep(-.052,.035,y);
      float fringe=exp(-abs(y)*30.)*.37;
      vec3 ice=mix(vec3(.08,.84,.69),vec3(.27,.29,.80),smoothstep(.015,.31,y+.092*sin(4.*a+t*.08)));
      float refl=mix(.88,.26+.066*s,w);
      float curtain=.26+.48*motion+.23*lift+.25*drop+.98*still+.65*ret;
      // The answering strand moves across the sky with the two stereo
      // parts. Its reflection follows the same rippled elevation as the moon.
      float trail=exp(-abs(y-.112-.064*cos(7.*a-t*.14)) * 14.);
      float shine=exp(-abs(a-.44*pan)*1.6);
      ice=mix(ice,vec3(.27,.65,1.),still*.42);
      ice=mix(ice,vec3(1.,.51,.19),ret*.69);
      vec3 ribbon=mix(vec3(.32,.68,1.),vec3(1.,.69,.36),ret);
      rgb+=ribbon*(still+ret)*refl*trail*fine*(.18+.34*shine)*smoothstep(.06,.19,h);
      rgb+=vec3(1.,.45,.17)*ret*exp(-abs(a)*2.65-abs(h-.09)*6.5)*refl*.63;
      rgb+=ice*(veil+fringe)*fine*soft*curtain*refl*smoothstep(.03,.13,h)*(1.-smoothstep(.62,1.08,h));
      float silk=y-.069-.032*sin(9.*a-drift*.67)-.018*breath.y*sin(28.*a+drift);
      float strand=(.15*motion+.17*breath.z+.13*breath.y)*exp(-abs(silk)*39.);
      rgb+=ice*strand*refl+vec3(1.,.72,.38)*breath.w*.26*refl*exp(-abs(h-.18)*8.-abs(a)*1.3);
      vec2 v=vec2((a-.426)*.95,h-.295);
      float moon=length(v);
      float lit=(1.-smoothstep(.032,.034,moon))*smoothstep(.030,.032,length(v-vec2(-.012,.009)));
      rgb+=vec3(1.,.83,.56)*refl*(lit*.94+.14*exp(-moon*14.)+.17*exp(-moon*48.));
      rgb+=vec3(.99,.74,.40)*w*exp(-abs(a-.426)*(25.-12.*min(sea,1.)))*(.04+.14*max(0.,s))*exp(-sea*3.2);

      if(el>.11 && el<1.46) {
          vec2 g=vec2(az*65.,el*72.);
          vec2 cell=floor(g);
          float seed=hash(cell);
          vec2 offset=vec2(hash(cell+17.),hash(cell-37.))*.64+.18;
          vec2 dl=fract(g)-offset;
          float star=exp(-dot(dl,dl)*230.)*smoothstep(.88,.998,seed);
          float fade=smoothstep(.12,.34,el)*(1.-smoothstep(1.17,1.46,el));
          rgb+=mix(vec3(.62,.85,1.),vec3(1.,.89,.67),seed)*star*fade*(.6+.12*sin(2.8*seed+t*.25));
      }
      return rgb;
}
vec3 orb(vec3 rgb,vec3 ray) {
    // Intersect an actual sphere at comfortable stereo distance. The outer
    // tick marks represent sound strength, the meniscus a relative estimate.
    vec3 toward=vec3(0.,.20+.48*fill-.26*still,-6.5)-eyePos;
    float radius=.63+.22*fill+.043*level-.16*still;
    float z=dot(ray,toward);
    if(z<=0.) return rgb;
    vec3 v=(ray*z-toward)/radius;
    float dist=length(v);
    if(dist>1.65) return rgb;
    vec3 ice=mix(vec3(.25,.87,1.),vec3(1.,.72,.35),warm);
    float opacity=1.-.56*still;
    rgb+=ice*(.13+.2*level)*exp(-11.*abs(dist-1.))*opacity;
    if(dist<=1.) {
        vec3 p=v-ray*sqrt(max(0.,1.-dist*dist));
        float rim=1.-max(0.,dot(p,-ray));
        float y=p.y-(fill*1.94-.97)-(.013+.018*level)*sin(6.*p.x+t*.97+2.*p.z)-.013*cos(9.*p.x-t*1.2);
        float submerged=1.-smoothstep(-.018,.018,y);
        float line=exp(-abs(y)*62.);
        vec3 deep=mix(vec3(.015,.065,.15),vec3(.11,.055,.13),warm);
        vec3 c=deep+ice*(.085+.54*rim*rim);
        c+=submerged*(.21+.22*p.y+.4*exp(-abs(y)*2.1)+.09*sin(8.*p.y+2.*p.z+t*.44))*ice;
        c+=ice*(line*.61+.35*pow(rim,5.));
        float shine=pow(max(0.,dot(p,normalize(vec3(-.5,.71,.46)))),46.);
        c+=vec3(.70,.91,1.)*shine*.49+vec3(.94,.89,.76)*pow(rim,14.);
        rgb=mix(rgb,c,(.68+submerged*.22+.10*rim)*opacity);
    }else if(dist<1.28) {
        float a=atan(v.x,-v.y)/5.40354+.5;
        float on=1.-smoothstep(level-.02,level+.02,a);
        float ring=abs(dist-1.15);
        float dots=abs(fract(a*96.+.5)-.5);
        if(a>0. && a<1.)rgb+=mix(vec3(.16,.29,.34),vec3(1.,.77,.35),on)*
           (1.-smoothstep(.009,.025,ring))*(1.-smoothstep(.08,.26,dots))*opacity;
    }
    return rgb;
}
void main() {
    vec3 v=normalize(vec3(mix(leftF,rightF,uv.x),mix(downF,upF,uv.y),-1.));
    vec3 ray=v+2.*cross(eyeQuat.xyz,cross(eyeQuat.xyz,v)+eyeQuat.w*v);
    vec3 rgb=orb(sky(ray),ray);
    if(showHud!=0 && ray.z<-.01) {
        vec2 point=eyePos.xy+ray.xy*((-6.-eyePos.z)/ray.z);
        vec2 at=vec2(.5+point.x/5.5,.5-point.y/(5.5*896./1536.));
        if(all(greaterThanEqual(at,vec2(0))) && all(lessThanEqual(at,vec2(1)))) {
            vec4 hud=texture(hudTex,at);
            rgb=rgb*(1.-hud.a)+hud.rgb;
            float d=length(point-vec2(cursorX,cursorY));
            rgb=mix(rgb,vec3(.015,.04,.05),1.-smoothstep(.064,.078,d));
            rgb=mix(rgb,vec3(1.,.84,.48),1.-smoothstep(.007,.015,abs(d-.048)));
            rgb+=vec3(1.)*(1.-smoothstep(.009,.019,d));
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
GLuint shader(GLenum type, const char *src) {
  GLuint s = glCreateShader(type);
  glShaderSource(s, 1, &src, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char l[2048] = {};
    GLsizei n = 0;
    glGetShaderInfoLog(s, sizeof(l), &n, l);
    __android_log_print(ANDROID_LOG_ERROR, TAG, "shader: %s", l);
    glDeleteShader(s);
    return 0;
  }
  return s;
}
// Transparent geometry is submitted in painter order. Use the same
// projection as the backdrop, including the asymmetric field of each eye.
struct WorldLayer {
  GLuint id = 0;
  GLint fire=-1,fuel=-1,air=-1,gatherSoft=-1,rustle=-1,impact=-1,quench=-1;
  Motion motion;
  GLint eyeQuat,eyePos,bounds,seconds,opening,flow,pulse,weight,worlds,night,srgb,fill,still,cursor,drawGauge,filmMix;
  void create(const char *vs,const char *fs) {
    std::string source(fs);
    const std::string marker="// DISPLAY_COLOR";
    auto where=source.find(marker);
    if(where!=std::string::npos)source.erase(where,marker.size());
    source.insert(source.find("void main("),COLOR_SOURCE);
    GLuint v=shader(GL_VERTEX_SHADER,vs),f=shader(GL_FRAGMENT_SHADER,source.c_str());
    if(v&&f){
      id=glCreateProgram();
      glAttachShader(id,v);
      glAttachShader(id,f);
      glLinkProgram(id);
    }
    if(v)glDeleteShader(v);
    if(f)glDeleteShader(f);
    GLint ok=0;
    if(id)glGetProgramiv(id,GL_LINK_STATUS,&ok);
    if(!ok){
      char log[1024]={};
      if(id)glGetProgramInfoLog(id,sizeof(log),nullptr,log);
      __android_log_print(ANDROID_LOG_ERROR,TAG,"Breathing layer link failed: %s",log);
      clear();
      return;
    }
    glUseProgram(id);
    auto find=[this](const char *key){return glGetUniformLocation(id,key);};
    glUniform1i(find("hudTex"),1);
    glUniform1i(find("filmTex"),0);
    glUniform1i(find("lakeTex"),0);
    glUniform1i(find("grain"),3);
    glUniform1i(find("surfaceTex"),4);
    glUniform1i(find("cloud"),5);
    glUniform1i(find("hearth"),6);
    rustle=find("rustle");
    impact=find("impact");
    quench=find("quench");
    air=find("air[0]");gatherSoft=find("gatherSoft");
    fire=find("fire");
    fuel=find("fuel");
    filmMix=find("filmMix");
    motion.bind(id);
    eyeQuat=find("eyeQuat");eyePos=find("eyePos");bounds=find("bounds");
    seconds=find("seconds");opening=find("opening");flow=find("flow");pulse=find("pulse");
    weight=find("weight");worlds=find("worlds");night=find("night");srgb=find("srgb");
    fill=find("fill");still=find("still");cursor=find("cursor");drawGauge=find("drawGauge");
  }
  void set(const Picture &s,const XrPosef &e,const XrFovf &f)const{
    glUseProgram(id);
    motion.set(s);
    glUniform4fv(fire,1,s.fire);
    glUniform3fv(fuel,1,s.fuel);
    if(air>=0)glUniform4fv(air,2,s.air);
    if(impact>=0)glUniform4fv(impact,1,s.impact);
    if(quench>=0)glUniform1f(quench,s.quench);
    if(gatherSoft>=0)glUniform2f(gatherSoft,s.drawIn,s.emberSoft);
    if(rustle>=0)glUniform1f(rustle,s.rustle);
    glUniform4f(eyeQuat,e.orientation.x,e.orientation.y,e.orientation.z,e.orientation.w);
    glUniform3f(eyePos,e.position.x,e.position.y,e.position.z);
    glUniform4f(bounds,std::tan(f.angleLeft),std::tan(f.angleRight),std::tan(f.angleDown),std::tan(f.angleUp));
    glUniform1f(seconds,s.liveSeconds);
    glUniform1f(opening,s.opening);glUniform1f(flow,s.flow);glUniform1f(pulse,s.pulse);
    glUniform1f(weight,s.worlds[1]);glUniform3fv(worlds,1,s.worlds);
    glUniform1i(night,s.night);glUniform1i(srgb,srgbFB?1:0);
    glUniform1f(fill,s.fill);glUniform1f(still,s.still);
    glUniform2f(cursor,s.cursorX,s.cursorY);
    glUniform1i(drawGauge,s.gauge && !(s.film && s.filmMix>.02f)?1:0);
    glUniform1f(filmMix,s.filmMix);
  }
  void clear(){if(id)glDeleteProgram(id);id=0;}
};
struct WorldLayers {
  WorldLayer air,lotus,cinema,readout;
  bool ready()const{return air.id&&lotus.id&&readout.id;}
  void create(){
    air.create(AIR_VS,AIR_FS);
    lotus.create(LOTUS_VS,LOTUS_FS);
    cinema.create(VS,SERENE_FS);
    readout.create(VS,READOUT_FS);
    if(ready())__android_log_print(ANDROID_LOG_INFO,TAG,"Breathing worlds ready");
  }
  void draw(const Picture &s,const XrPosef &eye,const XrFovf &f){
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    air.set(s,eye,f);
    if(s.worlds[0]+s.worlds[1]>.001f)glDrawArrays(GL_TRIANGLES,0,960*6);
    if(s.worlds[2]>.001f)glDrawArrays(GL_TRIANGLES,1680*6,13*16*6);
    if(s.worlds[1]>.001f){
      lotus.set(s,eye,f);
      glDrawArrays(GL_TRIANGLES,0,LOTUS_VERTICES);
      air.set(s,eye,f);
    }
    glDrawArrays(GL_TRIANGLES,960*6,720*6);
    overlay(s,eye,f);
    glDisable(GL_BLEND);
  }
  bool showing(const Picture &s)const{
    return s.skies<0 && s.film && s.filmMix>0 && cinema.id && readout.id;
  }
  void overlay(const Picture &s,const XrPosef &eye,const XrFovf &f){
    if(showing(s)){
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D,s.film);
      cinema.set(s,eye,f);
      glDrawArrays(GL_TRIANGLES,0,3);
    }
    if(s.hud){
      readout.set(s,eye,f);
      glDrawArrays(GL_TRIANGLES,0,3);
    }
  }
  void clear(){air.clear();lotus.clear();cinema.clear();readout.clear();}
} layers;
#include "fire_volume.h"
struct FireScene {
  FireVolume volume;
  WorldLayer pit,sparks,tracker;
  GLuint grain=0,tiles=0,hearth=0;
  void create(bool compact){
    std::string fragment(CAMP_FS);
    if(compact)fragment.insert(fragment.find('\n')+1,"#define CAMP_LOW\n");
    if(volume.create(compact)){
      std::string cached(fragment);
      cached.insert(cached.find('\n')+1,"#define CAMP_CACHED\n");
      pit.create(VS,cached.c_str());
      if(!pit.id)volume.clear();
    }
    if(!pit.id)pit.create(VS,fragment.c_str());
    sparks.create(SPARK_VS,SPARK_FS);
    tracker.create(TRACK_VS,TRACK_FS);
    if(!pit.id)return;
    std::vector<uint8_t> volume(64*64*64*4);
    uint32_t seed=93217;
    for(auto &v:volume){seed=seed*1664525u+1013904223u;v=seed>>24;}
    glGenTextures(1,&grain);
    glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_3D,grain);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage3D(GL_TEXTURE_3D,0,GL_RGBA8,64,64,64,0,GL_RGBA,GL_UNSIGNED_BYTE,volume.data());
    glGenTextures(1,&tiles);
    glActiveTexture(GL_TEXTURE4);glBindTexture(GL_TEXTURE_2D_ARRAY,tiles);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexStorage3D(GL_TEXTURE_2D_ARRAY,10,GL_RGBA8,512,512,3);
    glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,0,0,512,512,3,GL_RGBA,GL_UNSIGNED_BYTE,stillfield_fire_tiles);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glGenTextures(1,&hearth);
    glActiveTexture(GL_TEXTURE6);glBindTexture(GL_TEXTURE_2D_ARRAY,hearth);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexStorage3D(GL_TEXTURE_2D_ARRAY,11,GL_RGBA8,1024,1024,3);
    glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,0,0,1024,1024,3,GL_RGBA,GL_UNSIGNED_BYTE,stillfield_hearth);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glActiveTexture(GL_TEXTURE0);
  }
  void draw(const Picture &s,const XrPosef &eye,const XrFovf &f){
    glActiveTexture(GL_TEXTURE6);glBindTexture(GL_TEXTURE_2D_ARRAY,hearth);
    glActiveTexture(GL_TEXTURE4);glBindTexture(GL_TEXTURE_2D_ARRAY,tiles);
    glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_3D,grain);
    volume.advance(s);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,lakeTex);
    pit.set(s,eye,f);glDrawArrays(GL_TRIANGLES,0,3);
    glEnable(GL_BLEND);
    if(sparks.id){
      glBlendFunc(GL_ONE,GL_ONE);
      sparks.set(s,eye,f);glDrawArrays(GL_TRIANGLES,0,128*6);
    }
    // The hand target fades away completely at rest. A hand approaching the
    // right-side Tools area brings it back. Never hide a menu or warning.
    bool nearTools=std::abs(s.cursorX-1.77f)<1.02f&&std::abs(s.cursorY)<.86f;
    const bool full=!s.fireside||nearTools||s.liveSeconds<4.f;
    if(s.hud&&s.campTracker&&!full&&tracker.id){
      glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
      tracker.set(s,eye,f);glDrawArrays(GL_TRIANGLES,0,6);
    }else if(s.hud&&layers.readout.id&&(full||s.campTracker)){
      glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
      Picture overlay=s;
      if(s.fireside&&!nearTools)overlay.cursorX=99.f;
      layers.readout.set(overlay,eye,f);glDrawArrays(GL_TRIANGLES,0,3);
    }
    glDisable(GL_BLEND);
  }
  void clear(){
    pit.clear();sparks.clear();tracker.clear();volume.clear();
    if(grain)glDeleteTextures(1,&grain);
    if(tiles)glDeleteTextures(1,&tiles);
    if(hearth)glDeleteTextures(1,&hearth);
    grain=tiles=hearth=0;
  }
} fireScene;
struct SkyShader {
  GLint live,worlds,opening,flow,pulse;
  Motion motion;
  GLuint id = 0, noise = 0;
  GLint time, mix, left, right, up, down, cursorX, cursorY, eyeQuat, eyePos, night, hud, srgb;

  void create() {
    GLuint v = shader(GL_VERTEX_SHADER, VS), f = shader(GL_FRAGMENT_SHADER, SKY_FS);
    if (v && f) {
      id = glCreateProgram();
      glAttachShader(id, v);
      glAttachShader(id, f);
      glLinkProgram(id);
    }
    if (v) glDeleteShader(v);
    if (f) glDeleteShader(f);
    GLint ok = 0;
    if (id) glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
      char log[1024] = {};
      if (id) glGetProgramInfoLog(id, sizeof(log), nullptr, log);
      __android_log_print(ANDROID_LOG_ERROR, TAG, "Skies link failed: %s", log);
      if (id) glDeleteProgram(id);
      id = 0;
      return;
    }
    glUseProgram(id);
    // One deterministic tile. No per-frame CPU noise generation or headset downloads.
    std::vector<uint8_t> tile(256 * 256);
    uint32_t seed = 0x73921;
    for (auto &p : tile) {
      seed = seed * 1664525u + 1013904223u;
      p = seed >> 24;
    }
    glGenTextures(1, &noise);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, noise);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 256, 256, 0, GL_RED, GL_UNSIGNED_BYTE, tile.data());
    glUniform1i(glGetUniformLocation(id, "filmTex"), 0);
    glUniform1i(glGetUniformLocation(id, "hudTex"), 1);
    glUniform1i(glGetUniformLocation(id, "noiseTex"), 2);
    time = glGetUniformLocation(id, "t");
    motion.bind(id);
    live = glGetUniformLocation(id, "live");
    worlds = glGetUniformLocation(id, "worlds");
    opening = glGetUniformLocation(id, "opening");
    flow = glGetUniformLocation(id, "flow");
    pulse = glGetUniformLocation(id, "pulse");
    mix = glGetUniformLocation(id, "filmMix");
    left = glGetUniformLocation(id, "leftF");
    right = glGetUniformLocation(id, "rightF");
    up = glGetUniformLocation(id, "upF");
    down = glGetUniformLocation(id, "downF");
    cursorX = glGetUniformLocation(id, "cursorX");
    cursorY = glGetUniformLocation(id, "cursorY");
    eyeQuat = glGetUniformLocation(id, "eyeQuat");
    eyePos = glGetUniformLocation(id, "eyePos");
    night = glGetUniformLocation(id, "night");
    hud = glGetUniformLocation(id, "showHud");
    srgb = glGetUniformLocation(id, "srgb");
    __android_log_print(ANDROID_LOG_INFO, TAG, "Three skies ready");
  }
  void draw(const Picture &s, const XrPosef &eye, const XrFovf &f) {
    glUseProgram(id);
    motion.set(s);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, noise);
    glActiveTexture(GL_TEXTURE0);
    const bool interactive=s.skies<0 && s.liveSeconds>=0;
    glBindTexture(GL_TEXTURE_2D, !interactive && s.film ? s.film : lakeTex);
    // Negative time is the fjord prelude. Three Skies retains its own 0..60 clock.
    glUniform1f(time, interactive ? s.liveSeconds : s.skies - s.introSeconds);
    glUniform1i(live,interactive?1:0);
    glUniform3fv(worlds,1,s.worlds);
    glUniform1f(opening,s.opening);
    glUniform1f(flow,s.flow);
    glUniform1f(pulse,s.pulse);
    glUniform1f(mix, !interactive && s.film ? s.filmMix : 0.f);
    glUniform1i(srgb, srgbFB ? 1 : 0);
    glUniform1i(hud, !interactive && s.hud ? 1 : 0);
    glUniform1i(night, s.night);
    glUniform1f(left, std::tan(f.angleLeft));
    glUniform1f(right, std::tan(f.angleRight));
    glUniform1f(up, std::tan(f.angleUp));
    glUniform1f(down, std::tan(f.angleDown));
    glUniform1f(cursorX, s.cursorX);
    glUniform1f(cursorY, s.cursorY);
    glUniform4f(eyeQuat, eye.orientation.x, eye.orientation.y, eye.orientation.z, eye.orientation.w);
    glUniform3f(eyePos, eye.position.x, eye.position.y, eye.position.z);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  void clear() {
    if (id) glDeleteProgram(id);
    if (noise) glDeleteTextures(1, &noise);
    id = noise = 0;
  }
} skies;
} // namespace
static bool compactScene=true;
bool startScene(bool srgb,bool compact) {
  if (ready)
    return true;
  compactScene=compact;
  srgbFB = srgb;
  GLuint v = shader(GL_VERTEX_SHADER, VS), f = shader(GL_FRAGMENT_SHADER, FS);
  if (!v || !f)
    return false;
  prog = glCreateProgram();
  glAttachShader(prog, v);
  glAttachShader(prog, f);
  glLinkProgram(prog);
  glDeleteShader(v);
  glDeleteShader(f);
  GLint ok = 0;
  glGetProgramiv(prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    glDeleteProgram(prog);
    prog = 0;
    return false;
  }
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);
  glGenTextures(1, &lakeTex);
  glGenTextures(1, &hudTex);
  for (GLuint tex : {lakeTex, hudTex}) {
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, lakeTex);
  if (!uploadLake())
    return false;
  glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, hudTex);
  if(uploadHud())glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
  ut = glGetUniformLocation(prog, "t");
  lakeMotion.bind(prog);
  uf = glGetUniformLocation(prog, "fill");
  ul = glGetUniformLocation(prog, "level");
  us = glGetUniformLocation(prog, "still");
  ur = glGetUniformLocation(prog, "ret");
  uw = glGetUniformLocation(prog, "warm");
  up = glGetUniformLocation(prog, "pan");
  ux = glGetUniformLocation(prog, "lift");
  un = glGetUniformLocation(prog, "night");
  ushowHud = glGetUniformLocation(prog, "showHud");
  ud = glGetUniformLocation(prog, "leftF");
  uu = glGetUniformLocation(prog, "rightF");
  udn = glGetUniformLocation(prog, "upF");
  udd = glGetUniformLocation(prog, "downF");
  ucx = glGetUniformLocation(prog, "cursorX");
  ucy = glGetUniformLocation(prog, "cursorY");
  uLake = glGetUniformLocation(prog, "lakeTex");
  uHud = glGetUniformLocation(prog, "hudTex");
  uqx = glGetUniformLocation(prog, "eyeQuat");
  upx = glGetUniformLocation(prog, "eyePos");
  uDrop = glGetUniformLocation(prog, "drop");
  uSrgb = glGetUniformLocation(prog, "srgb");
  skies.create();
  layers.create();
  fireScene.create(compact);
  ready = true;
  __android_log_print(ANDROID_LOG_INFO, TAG, "scene ready with lake and HUD textures");
  return true;
}
bool campSceneReady(){return ready&&fireScene.pit.id&&layers.readout.id;}
void drawScene(const Picture &s, const XrPosef &eye, const XrFovf &f, int w, int h) {
  if (!ready && !startScene(false,compactScene))
    return;
  glViewport(0, 0, w, h);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(vao);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, lakeTex);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, hudTex);
  if(uploadHud())glGenerateMipmap(GL_TEXTURE_2D);
  if (s.skies >= 0 && skies.id) {
    skies.draw(s, eye, f);
    return;
  }
  if(s.camp && campSceneReady()){
    fireScene.draw(s,eye,f);
    return;
  }
  if (s.liveSeconds>=0 && skies.id && layers.ready() && s.worlds[0]+s.worlds[1]+s.worlds[2]>.0001f) {
    skies.draw(s,eye,f);
    layers.draw(s,eye,f);
    return;
  }
  glUseProgram(prog);
  lakeMotion.set(s);
  glUniform1i(uSrgb, srgbFB ? 1 : 0);
  glUniform1f(uDrop, s.drop);
  glUniform1i(uLake, 0);
  glUniform1i(uHud, 1);
  glUniform1f(ut, s.time);
  glUniform1f(uf, std::clamp(s.fill, 0.f, 1.f));
  glUniform1f(ul, std::clamp(s.level, 0.f, 1.f));
  glUniform1f(us, std::clamp(s.still, 0.f, 1.f));
  glUniform1f(ur, std::clamp(s.returning, 0.f, 1.f));
  glUniform1f(uw, std::clamp(s.warm, 0.f, 1.f));
  glUniform1f(up, s.pan);
  glUniform1f(ux, std::clamp(s.lift, 0.f, 1.f));
  glUniform1i(un, s.night);
  const bool overlay=layers.showing(s);
  glUniform1i(ushowHud, s.hud && !overlay ? 1 : 0);
  glUniform1f(ud, std::tan(f.angleLeft));
  glUniform1f(uu, std::tan(f.angleRight));
  glUniform1f(udn, std::tan(f.angleUp));
  glUniform1f(udd, std::tan(f.angleDown));
  glUniform1f(ucx, s.cursorX);
  glUniform1f(ucy, s.cursorY);
  glUniform4f(uqx, eye.orientation.x, eye.orientation.y, eye.orientation.z, eye.orientation.w);
  glUniform3f(upx, eye.position.x, eye.position.y, eye.position.z);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  if(overlay){
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    layers.overlay(s,eye,f);
    glDisable(GL_BLEND);
  }
}
void endScene() {
  fireScene.clear();
  layers.clear();
  skies.clear();
  if (lakeTex)
    glDeleteTextures(1, &lakeTex);
  if (hudTex)
    glDeleteTextures(1, &hudTex);
  if (vao)
    glDeleteVertexArrays(1, &vao);
  if (prog)
    glDeleteProgram(prog);
  vao = prog = lakeTex = hudTex = 0;
  ready = false;
}
} // namespace still
