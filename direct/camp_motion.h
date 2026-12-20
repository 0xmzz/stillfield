#pragma once
// A 5 x 5 x 8 atlas of 3D VDB frames. Static upload replaces 24 recurring
// texture transfers per second. Interpolation and advection run once for both eyes.
extern "C" const unsigned char stillfield_camp_motion[],stillfield_camp_motion_end[];
struct CampMotion {
    static constexpr int count=200, X=56,Y=60,Z=84, header=(count+1)*4;
    static constexpr int W=5*X,H=5*Y,D=8*Z;
    GLuint tex=0;
    int loaded[2]={-1,-1};
    GLint blend=-1,frames=-1;
    float phase=0;
    bool enabled=false;
    static uint32_t offset(int frame){
        uint32_t x=0;std::memcpy(&x,stillfield_camp_motion+4*frame,4);return x;
    }
    static bool decode(int frame,uint8_t *atlas){
        const auto size=uintptr_t(stillfield_camp_motion_end)-uintptr_t(stillfield_camp_motion);
        if(size<header||frame<0||frame>=count)return false;
        uint32_t lo=offset(frame),hi=offset(frame+1);
        if(hi<=lo||hi>size-header)return false;
        const auto *data=stillfield_camp_motion+header;
        const int base=frame%5*X+frame/5%5*Y*W+frame/25*Z*H*W;
        while(lo<hi){
            if(hi-lo<4)return false;
            const unsigned row=data[lo]+256u*data[lo+1],x=data[lo+2],run=data[lo+3];
            lo+=4;
            if(row>=Y*Z||x+run>X||run==0||hi-lo<run)return false;
            std::memcpy(atlas+base+row/Y*W*H+row%Y*W+x,data+lo,run);
            lo+=run;
        }
        return true;
    }
    void create(GLuint program){
        blend=glGetUniformLocation(program,"motionBlend");
        frames=glGetUniformLocation(program,"motionFrame[0]");
        glUniform1f(blend,-1.f);
        glUniform1i(glGetUniformLocation(program,"motionAtlas"),6);
#ifndef SF_NO_MOTION
        GLint limit=0;glGetIntegerv(GL_MAX_3D_TEXTURE_SIZE,&limit);
        if(blend<0||frames<0||limit<D)return;
        std::vector<uint8_t> voxels;
        try{voxels.resize(W*H*D);}catch(...){return;}
        for(int i=0;i<count;i++)if(!decode(i,voxels.data()))return;
        glActiveTexture(GL_TEXTURE6);
        glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_3D,tex);
        glTexStorage3D(GL_TEXTURE_3D,1,GL_R8,W,H,D);
        glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexSubImage3D(GL_TEXTURE_3D,0,0,0,0,W,H,D,GL_RED,GL_UNSIGNED_BYTE,voxels.data());
        glActiveTexture(GL_TEXTURE0);
        if(glGetError()!=GL_NO_ERROR){clear();return;}
        enabled=true;
        __android_log_print(ANDROID_LOG_INFO,TAG,"3D camp motion active: 200 frames");
#endif
    }
    void advance(const Picture &s,float dt){
        if(!enabled)return;
        if(dt>0.f){
            float pace=.95f+.078f*std::sin(.51f*s.liveSeconds)+.16f*s.fire[0]+.087f*s.fire[2];
            phase=std::fmod(phase+24.f*dt*pace,float(count));
        }else phase=std::fmod(std::max(0.f,s.liveSeconds)*24.f,float(count));
        int a=int(phase);
        GLfloat origin[6];
        for(int i=0;i<2;++i){
            int f=loaded[i]=(a+i)%count;
            origin[i*3]=float(f%5)*.2f;
            origin[i*3+1]=float(f/5%5)*.2f;
            origin[i*3+2]=float(f/25)*.125f;
        }
        glActiveTexture(GL_TEXTURE6);glBindTexture(GL_TEXTURE_3D,tex);
        glActiveTexture(GL_TEXTURE5);
        glUniform3fv(frames,2,origin);glUniform1f(blend,phase-a);
    }
    void clear(){
        if(tex)glDeleteTextures(1,&tex);
        tex=0;loaded[0]=loaded[1]=-1;
        enabled=false;phase=0;blend=frames=-1;
    }
};
