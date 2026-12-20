#pragma once
extern "C" const unsigned char stillfield_light150[];
// Layers 0-1 are direct visibility from the Quest. Layers 2-4 are diffuse
// transport and exposure from the same stationary scene, available at start.
struct HearthLight {
    HearthQuery query;
    struct Inputs {
        GLint weights=-1,mix=-1,lobes=-1,centre=-1;
        void bind(GLuint program){
            if(!program)return;
            weights=glGetUniformLocation(program,"rayWeights[0]");
            mix=glGetUniformLocation(program,"lightMix");
            lobes=glGetUniformLocation(program,"rayLobes[0]");
            centre=glGetUniformLocation(program,"fireCentre");
        }
    } surface,ground;
    GLuint field=0;
    float weights[8]={},lobes[24]={},centre[3]={},base[3]={};
    float blend=0,stamp=-100,frame=-100,clock=0,flux=0;
    bool uploaded=false,enabled=true,hasFilm=false;
    void create(GLuint shore,GLuint pit){
        surface.bind(shore);ground.bind(pit);
        if(!enabled || ground.mix<0 || surface.mix<0)return;
        glActiveTexture(GL_TEXTURE13);glGenTextures(1,&field);
        glBindTexture(GL_TEXTURE_2D_ARRAY,field);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY,1,GL_RGBA8,HearthQuery::width,HearthQuery::height,5);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,0,2,HearthQuery::width,HearthQuery::height,3,
                        GL_RGBA,GL_UNSIGNED_BYTE,stillfield_light150);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glActiveTexture(GL_TEXTURE0);
        if(glGetError()==GL_NO_ERROR){
            __android_log_print(ANDROID_LOG_INFO,TAG,"Diffuse bounce ready for hearth and soil");
            query.start();
        }else{
            glDeleteTextures(1,&field);field=0;
            __android_log_print(ANDROID_LOG_WARN,TAG,"Using fallback illumination");
        }
    }
    void advance(const Picture &s,const float *pockets){
        if(field){glActiveTexture(GL_TEXTURE13);glBindTexture(GL_TEXTURE_2D_ARRAY,field);}
        if(stamp==s.liveSeconds&&frame==s.time)return;
        stamp=s.liveSeconds;frame=s.time;
        timespec ts{};clock_gettime(CLOCK_MONOTONIC,&ts);
        clock=float((ts.tv_sec%64)+ts.tv_nsec*1.e-9);
        // Keep the remaining bed light low and steady during a gust. This
        // also locates the broad source if film playback is unavailable.
        base[0]=.12f*(pockets[1]-pockets[0])+.14f*s.air[2];
        base[1]=.32f-.17f*s.quench;
        base[2]=.108f+.082f*(pockets[2]-pockets[3])+.12f*s.air[3];
        if(!field)return;
        if(!uploaded){
            const auto *pixels=query.result();
            if(!pixels)return;
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,0,0,HearthQuery::width,HearthQuery::height,2,
                            GL_RGBA,GL_UNSIGNED_BYTE,pixels->data());
            uploaded=glGetError()==GL_NO_ERROR;
            if(uploaded)__android_log_print(ANDROID_LOG_INFO,TAG,"Ray field active for hearth and soil");
            query.stop();
        }
        if(uploaded)blend=std::min(1.f,blend+.024f);
    }
    void follow(const SplitFlame &film,bool use){
        hasFilm=use && film.enabled;
        flux=0;
        HearthBasis::project(base,weights);
        // Bias toward the bank only when the flames recede to nothing.
        constexpr float bank=.12f;
        for(float &v:weights)v*=bank;
        for(int i=0;i<3;i++)centre[i]=bank*base[i];
        for(int j=0;j<3;j++){
            const float *p=hasFilm?film.lights[j]:base;
            const float energy=hasFilm?std::max(0.f,p[3]):0.f;
            flux+=energy;
            HearthBasis::project(p,lobes+j*8);
            for(int i=0;i<8;i++)weights[i]+=lobes[j*8+i]*energy;
            for(int i=0;i<3;i++)centre[i]+=p[i]*energy;
        }
        for(float &v:weights)v/=bank+flux;
        for(float &v:centre)v/=bank+flux;
    }
    void send(const Inputs &u)const{
        glUniform4fv(u.weights,2,weights);
        if(u.lobes>=0)glUniform4fv(u.lobes,6,lobes);
        if(u.centre>=0)glUniform3fv(u.centre,1,centre);
        glUniform4f(u.mix,enabled?blend:0.f,enabled && field?1.f:0.f,flux,hasFilm?1.f:0.f);
    }
    void clear(){
        query.stop();
        if(field)glDeleteTextures(1,&field);
        field=0;uploaded=false;blend=0;stamp=frame=-100;surface={};ground={};
    }
};
