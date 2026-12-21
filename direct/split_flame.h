#pragma once
// One accent from the original fire, two motion-matched paths through a
// second fire. Sample once per stereo pair for both the light and the flame.
extern "C" const unsigned char stillfield_flame147[],stillfield_flame147_end[],stillfield_split147[];
extern "C" const unsigned char stillfield_plume148[],stillfield_plume148_end[];
struct SplitFlame {
    static constexpr int N=240,S=256,header=3*4*4*N;
    static constexpr int count=800,side=192,table=32768,base=table+32*count;
    GLuint strips=0,material=0,plume=0;
    int length=0;
    GLint slices=-1,roots=-1,lamps=-1,hasWood=-1,feet=-1,hearthFeet=-1;
    float frame[3][4]={},shape[3][4]={},lights[3][4]={},sites[3][4]={};
    GLint leanLoc=-1;
    float lean[3]={};
    float stamp=-1;
    bool enabled=false;
    static unsigned word(int index){
        uint16_t x;
        std::memcpy(&x,stillfield_plume148+2*index,sizeof x);
        return x;
    }
    // Smooth deterministic fluctuations. Even the shortest time warp has
    // a bounded derivative, so the recorded fire always runs forwards.
    static float drift(float t,unsigned seed){
        auto value=[](unsigned x){
            x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;
            return (x>>8)*(1.f/8388608.f)-1.f;
        };
        unsigned i=unsigned(t);
        float u=t-float(i);
        u=u*u*(3.f-2.f*u);
        return (1.f-u)*value(i+seed)+u*value(i+seed+1);
    }
    static GLuint upload(int width,int layers,int levels,int unit,const unsigned char *src){
        GLuint tex=0;
        glActiveTexture(GL_TEXTURE0+unit);
        glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D_ARRAY,tex);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY,levels,GL_RGBA8,width,width,layers);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,0,0,width,width,layers,GL_RGBA,GL_UNSIGNED_BYTE,src);
        if(levels>1)glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,levels==1?GL_LINEAR:GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        if(levels==1){
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        }
        glActiveTexture(GL_TEXTURE0);
        if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&tex);return 0;}
        return tex;
    }
    void create(GLuint pit,GLuint shore){
        glUseProgram(pit);
        slices=glGetUniformLocation(pit,"slices[0]");
        roots=glGetUniformLocation(pit,"rootSize[0]");
        leanLoc=glGetUniformLocation(pit,"columnLean");
        feet=glGetUniformLocation(pit,"fireFeet[0]");
        glUniform1i(glGetUniformLocation(pit,"flameFilm"),15);
        // The rock material also uses unit 10 during its own, earlier pass.
        glUniform1i(glGetUniformLocation(pit,"plumeFilm"),10);
        if(!shore)return;
        glUseProgram(shore);
        lamps=glGetUniformLocation(shore,"fireSpots[0]");
        hearthFeet=glGetUniformLocation(shore,"fireFeet[0]");
        hasWood=glGetUniformLocation(shore,"splitReady");
        glUniform1i(glGetUniformLocation(shore,"splitTex"),2);
        material=upload(1024,4,11,2,stillfield_split147);
        glUniform1i(hasWood,material!=0);
        GLint limit=0;glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&limit);
        if(slices<0||roots<0||lamps<0||feet<0||hearthFeet<0||limit<N||
           uintptr_t(stillfield_flame147_end)-uintptr_t(stillfield_flame147)!=header+N*S*S*4)return;
        strips=upload(S,N,1,15,stillfield_flame147+header);
        enabled=strips!=0;
        if(enabled && limit>=count && uintptr_t(stillfield_plume148_end)-uintptr_t(stillfield_plume148)==base+count*side*side*4){
            length=word(0);
            if(length<2||length>=table/2)length=0;
            for(int j=1;j<=length;j++)if(word(j)>=count)length=0;
            if(length)plume=upload(side,count,1,10,stillfield_plume148+base);
        }
        __android_log_print(ANDROID_LOG_INFO,TAG,"Plume film: %d layers, %d route frames, GPU limit %d",plume?count:0,length,limit);
        if(enabled)__android_log_print(ANDROID_LOG_INFO,TAG,"Split flame: 240 frames, three roots, wood %d",int(material!=0));
    }
    void advance(const Picture& s,const Combustion& wood){
        if(!enabled)return;
        if(s.liveSeconds==stamp)return;
        stamp=s.liveSeconds;
        auto sat=[](float x){return std::clamp(x,0.f,1.f);};
        const float t=std::max(0.f,stamp);
        // A shared cross-draft pulls the tips together. Offsets and lags
        // are in hearth space so a stereo pair sees one moving column.
        const float draft=.172f*drift(.54f*t,1001)+.084f*drift(1.47f*t,1107);
        for(int k=0;k<3;k++){
            std::memcpy(sites[k],wood.roots[k],sizeof sites[k]);
            const float x=sites[k][0];
            const float gas=sites[k][3];
            auto thermal=[&](int ch){return wood.site(k,ch);};
            const bool routed=plume && k!=0;
            const float rate=routed?(k==1?21.2f:25.45f):(k==0?23.36f:k==1?24.97f:26.41f);
            const float offset=routed?(k==1?327.f:5569.f):77.f*k+36.f;
            const float warp=14.f*drift(.183f*t,731*k+57)+2.4f*drift(.91f*t,211*k+10);
            const int period=routed?length:N;
            const float phase=std::fmod(t*rate+offset+warp,float(period));
            const int index=int(phase),next=(index+1)%period;
            const float blend=phase-float(index);
            const int a=routed?word(1+index):index,b=routed?word(1+next):next;
            auto record=[&](int id){return routed?stillfield_plume148+table+32*id:stillfield_flame147+16*(3*id+k);};
            float m[4],n[4];
            std::memcpy(m,record(a),16);
            std::memcpy(n,record(b),16);
            for(int j=0;j<3;j++)m[j]+=(n[j]-m[j])*blend;
            if(routed && k==2)m[0]=-m[0];
            const float dx=x*s.campFacing[1]-sites[k][2]*s.campFacing[0]-s.impact[0];
            const float focus=std::exp(-18.f*dx*dx);
            const float kill=sat(s.quench*(.86f+.28f*focus)+.25f*std::hypot(s.air[0],s.air[1])*focus);
            const float jet=std::hypot(s.air[2],s.air[3]);
            // A gust can leave a bright coal without a single open flame.
            // Each photographed layer and lamp must earn its own ignition.
            const float alight=Combustion::ease(gas*3.86f);
            const float fed=alight*sat(.28f+.24f*s.fuel[0]+.25f*thermal(0)+.45f*gas+.09f*s.fire[1]+.16f*s.fire[2]);
            const float energy=fed*(1.f-s.coalFade)*(1.f-kill);
            const float q=sat(.37f*gas+.44f*s.fuel[0]+.39f*thermal(0)+.24f*s.fire[2]+.08f*s.drawIn)*(.36f+.64f*alight);
            const float draw=drift(t*.76f,97*k+81);
            const float flick=drift(t*1.94f,47*k+383);
            // Each tongue has its own slower feed cycle. Leave holes across
            // the front log, even when the centre is burning vigorously.
            const float feed=Combustion::ease(.59f+.52f*drift(t*.68f,217*k+24)+.17f*flick);
            const float twig=k==0?wood.starterFuel*(1.f-s.fuel[0]):0.f;
            const float fringe=k==1?.79f+.21f*feed:.35f+.65f*feed;
            lean[k]=(draft+.085f*draw-.51f*x)*(.58f+.42f*q)*(1.f-.72f*kill);
            const float lift=(1.f+.142f*draw+.051f*flick)*(.74f+.26f*fringe);
            const float h=lift*(routed?(k==1?1.23f:.858f):(k==1?.954f:k==0?.788f:.86f))*(.31f+.73f*q+.061f*s.fire[2])*
                          (1.f-.78f*s.coalFade)*(1.f-.72f*kill)*(1.f-.38f*jet);
            const float w=(routed?(k==1?.648f:.358f):(k==1?.462f:.341f))*(.56f+.44f*q)*(1.f-.44f*kill)*(1.f-.103f*draw);
            const float burning=plume?(k==1?1.58f+.16f*draw:(k==0?.83f:1.07f)+.27f*draw+.075f*flick):(k==1?1.36f:1.09f);
            // A small exposed starter reads as a distinct yellow flame
            // against fresh wood. Its light expires with the same fuel.
            const float power=energy*((.74f+.26f*q)*burning*fringe+.94f*twig);
            frame[k][0]=float(a);frame[k][1]=float(b);frame[k][2]=blend;frame[k][3]=power;
            shape[k][0]=w;shape[k][1]=h;shape[k][2]=.70f+.39f*focus;shape[k][3]=routed?2.f:1.f;
            const float rise=h*std::max(.03f,m[1]-(routed?.122f:0.f)), deflect=rise*shape[k][2];
            const float driftX=w*m[0]+.99f*(s.campFacing[1]*s.air[2]-s.campFacing[0]*s.air[3])*deflect;
            lights[k][0]=x+driftX*s.campFacing[1]+s.air[2]*deflect+.67f*rise*lean[k];
            lights[k][1]=sites[k][1]+rise;
            lights[k][2]=sites[k][2]-driftX*s.campFacing[0]+s.air[3]*deflect;
            lights[k][3]=power*m[2];
        }
    }
    void surfaces(bool use){
        if(material){glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D_ARRAY,material);}
        const float zero[12]={};
        glUniform4fv(lamps,3,(enabled&&use)?lights[0]:zero);
        glUniform4fv(hearthFeet,3,(enabled&&use)?sites[0]:zero);
    }
    void draw(bool use){
        if(slices<0)return;
        const float zero[12]={};
        if(strips){glActiveTexture(GL_TEXTURE15);glBindTexture(GL_TEXTURE_2D_ARRAY,strips);}
        if(plume){glActiveTexture(GL_TEXTURE10);glBindTexture(GL_TEXTURE_2D_ARRAY,plume);}
        glUniform3fv(leanLoc,1,(enabled&&use)?lean:zero);
        glUniform4fv(slices,3,(enabled&&use)?frame[0]:zero);
        glUniform4fv(roots,3,(enabled&&use)?shape[0]:zero);
        glUniform4fv(feet,3,(enabled&&use)?sites[0]:zero);
        glActiveTexture(GL_TEXTURE0);
    }
    void clear(){
        if(strips)glDeleteTextures(1,&strips);
        if(plume)glDeleteTextures(1,&plume);
        if(material)glDeleteTextures(1,&material);
        *this=SplitFlame{};
    }
};
