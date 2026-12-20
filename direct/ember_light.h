#pragma once
// Fixed wood and stone make low-altitude transport linear in 24 emitters.
// The reciprocal cascades run during the asset bake. On the Quest a small
// weighted sum updates both eyes, with no readback or per-light draw calls.
extern "C" const unsigned char stillfield_ember_matrix[];
struct EmberLight {
    static constexpr int side=64, cells=side*side;
    GLuint map=0;
    GLint pitGain=-1,rockGain=-1;
    float stamp=-1;
    bool valid=false;
    void create(GLuint ground,GLuint stone){
#ifndef SF_SKIP_BOUNCE
        if(!ground||!stone)return;
        pitGain=glGetUniformLocation(ground,"bounceGain");
        rockGain=glGetUniformLocation(stone,"bounceGain");
        if(pitGain<0||rockGain<0)return;
        glActiveTexture(GL_TEXTURE14);
        glGenTextures(1,&map);glBindTexture(GL_TEXTURE_2D,map);
        glTexStorage2D(GL_TEXTURE_2D,1,GL_R8,side,side);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        for(GLenum k:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T})
            glTexParameteri(GL_TEXTURE_2D,k,GL_CLAMP_TO_EDGE);
        glActiveTexture(GL_TEXTURE0);
        if(glGetError()!=GL_NO_ERROR)clear();
#endif
    }
    void advance(const Picture &s,const Combustion &wood){
        if(!map)return;
        glActiveTexture(GL_TEXTURE14);glBindTexture(GL_TEXTURE_2D,map);
        if(valid&&stamp==s.liveSeconds)return;
        stamp=s.liveSeconds;
        alignas(32) float sum[cells]={};
        for(int i=0;i<24;i++){
            const float *p=wood.parts[i];
            const float heat=std::max(0.f,p[0]-.12f);
            const float breathe=.94f+.06f*std::sin(3.12f*stamp+.81f*i);
            // Hot char keeps lighting the ground when moving air tears
            // flames away. Ash and spent fuel soften the local contribution.
            float emission=(.90f*heat*heat+.32f*p[2]+.76f*p[3]+.09f*s.fire[2])
                *(1.f-.61f*wood.ash[i])*(1.f-.37f*wood.fuelLoss[i])*breathe;
            emission*= (1.f-.14f*s.emberSoft)*(1.f+.045f*s.coalBeat);
            const unsigned char *plane=stillfield_ember_matrix+cells*i;
            for(int j=0;j<cells;j++)sum[j]+=float(plane[j])*emission;
        }
        alignas(32) unsigned char energy[cells];
        for(int j=0;j<cells;j++)
            energy[j]=static_cast<unsigned char>(std::clamp(sum[j]*(255.f/2048.f)+.5f,0.f,255.f));
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,side,side,GL_RED,GL_UNSIGNED_BYTE,energy);
        valid=true;
    }
    void send(GLint loc)const{if(loc>=0)glUniform1f(loc,valid?1.f:0.f);}
    void clear(){
        if(map)glDeleteTextures(1,&map);
        map=0;stamp=-1;valid=false;pitGain=rockGain=-1;
    }
};
