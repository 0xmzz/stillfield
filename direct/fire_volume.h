#pragma once
// Shared, camera-independent heat transport for standalone Quest. Include inside
// scene.cpp's local namespace after the shader compiler.
#include "camp_motion.h"
struct FireVolume {
  CampMotion motion;
  GLuint program=0,field[2]={};
  GLint fire=-1,fuel=-1,air=-1,gather=-1,seconds=-1,step=-1,rustle=-1,impact=-1,quench=-1;
  int front=0;
  GLint bankAngle=-1,coalState=-1,thermal=-1,feet=-1;
  float prior=-1;
  int nx=84,ny=96,nz=60;
  bool create(bool compact){
    nx=compact?64:84; ny=compact?72:96; nz=compact?48:60;
    GLint major=0,minor=0;
    glGetIntegerv(GL_MAJOR_VERSION,&major);glGetIntegerv(GL_MINOR_VERSION,&minor);
    if(major<3||(major==3 && minor<1))return false;
    std::string source(CAMP_FS);
    source.replace(0,source.find('\n'),"#version 310 es\n#define CAMP_STEP");
    GLuint comp=shader(GL_COMPUTE_SHADER,source.c_str());
    if(!comp)return false;
    program=glCreateProgram();glAttachShader(program,comp);glLinkProgram(program);glDeleteShader(comp);
    GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if(!ok){clear();return false;}
    glUseProgram(program);
    const auto find=[this](const char *name){return glGetUniformLocation(program,name);};
    glUniform1i(find("cloud"),5);glUniform1i(find("grain"),3);
    seconds=find("seconds");step=find("timeStep");air=find("air[0]");
    rustle=find("rustle");
    bankAngle=find("bankAngle");
    impact=find("impact");
    quench=find("quench");
    coalState=find("coalState");
    thermal=find("burnSources");
    feet=find("fireFeet[0]");
    fire=find("fire");fuel=find("fuel");gather=find("gatherSoft");
    glActiveTexture(GL_TEXTURE5);glGenTextures(2,field);
    for(GLuint tex:field){
      glBindTexture(GL_TEXTURE_3D,tex);
      glTexStorage3D(GL_TEXTURE_3D,1,GL_RGBA8,nx,ny,nz);
      glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
      glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
      for(GLenum k:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T,GL_TEXTURE_WRAP_R})
        glTexParameteri(GL_TEXTURE_3D,k,GL_CLAMP_TO_EDGE);
    }
    glActiveTexture(GL_TEXTURE0);
    if(glGetError()!=GL_NO_ERROR){clear();return false;}
    motion.create(program);
    return true;
  }
  void advanceImpl(const Picture &s,const float *heat,const float *sites){
    if(!program)return;
    glActiveTexture(GL_TEXTURE5);
    // Both eyes get precisely the same field and clock. A discontinuity in
    // scene time strands old heat and restarts the simulation from the logs.
    if(s.liveSeconds!=prior){
      float dt=s.liveSeconds-prior;
      if(s.resetFire || prior<0 || dt<=0 || dt>.12f)dt=0;
      prior=s.liveSeconds;
      glUseProgram(program);
      motion.advance(s,dt);
      glUniform4fv(fire,1,s.fire);glUniform3fv(fuel,1,s.fuel);
      glUniform4fv(air,2,s.air);glUniform2f(gather,s.drawIn,s.emberSoft);
      glUniform1f(seconds,s.liveSeconds);glUniform1f(step,dt);
      glUniform1f(rustle,s.rustle);
      glUniform2fv(bankAngle,1,s.campFacing);
      glUniform4fv(impact,1,s.impact);
      glUniform1f(quench,s.quench);
      if(feet>=0){
        const float zero[12]={};
        glUniform4fv(feet,3,sites?sites:zero);
      }
      glUniform2f(coalState,s.coalFade,s.coalBeat);
      if(thermal>=0){
        float zero[4]={};
        glUniform4fv(thermal,1,heat?heat:zero);
      }
      glBindTexture(GL_TEXTURE_3D,field[front]);
      front=1-front;
      glBindImageTexture(0,field[front],0,GL_TRUE,0,GL_WRITE_ONLY,GL_RGBA8);
      glDispatchCompute(nx/4,ny/4,nz/4);
      glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    }
    glBindTexture(GL_TEXTURE_3D,field[front]);
  }
  void advance(const Picture &s,const Shore &source){ advanceImpl(s,source.thermal(),source.wood.roots[0]); }
  void advance(const Picture &s){ advanceImpl(s,nullptr,nullptr); }
  void clear(){
    motion.clear();
    if(program)glDeleteProgram(program);
    if(field[0])glDeleteTextures(2,field);
    program=field[0]=field[1]=0;front=0;prior=-1;
  }
};
