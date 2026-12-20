#include "../combustion.h"
#include "../airflow.h"
#include <cassert>
#include <cstdio>

struct Run {
    Combustion model;
    still::AirColumn air;
    void step(float t, float v, float aim, float bed=.54f, float heat=.43f, float fade=0.f){
        float jet[8],patch[4];
        air.step(t,v,aim,-.12f,-.992f,jet,0,-.10f,0,patch);
        model.step(t,bed,heat,0.f,patch[2],patch[3],fade,air.quench);
        for(int k=0;k<3;k++){
            assert(model.roots[k][3]==model.site(k,2));
            assert(model.site(k,2)>=0 && model.site(k,2)<=1);
        }
        for(float p:model.primed)assert(std::isfinite(p) && p>=0 && p<=1);
    }
};
static void test(int fps,int k,float aim){
    Run r;
    int other=k==0?2:0;
    float catchHere=-1,catchThere=-1, hot=0, far=0;
    float damage[24]={},marks[24]={};
    for(int f=0;f<8*fps;f++){
        float t=float(f)/fps;
        r.step(t,t>=1.f && t<3.f?.91f:0.f,aim);
        auto &m=r.model;
        for(int i=0;i<24;i++){
            assert(m.parts[i][1]>=damage[i]); damage[i]=m.parts[i][1];
            assert(m.scorch[i]>=marks[i]); marks[i]=m.scorch[i];
        }
        if(f==3*fps-1){
            hot=m.site(k,0); far=m.site(other,0);
            assert(hot>far+.19f);
            assert(m.site(k,2)<.01f);
        }
        if(t>=3.f && t<=3.25f) assert(m.site(k,2)<.01f);
        if(t>3.f && m.site(k,2)>.12f && catchHere<0)catchHere=t-3.f;
        if(t>3.f && m.site(other,2)>.12f && catchThere<0)catchThere=t-3.f;
    }
    printf("%d Hz, site %d: stored heat %.2f far %.2f, catch %.3fs far %.3fs\n",
           fps,k,hot,far,catchHere,catchThere);
    assert(catchHere>.3f && catchHere<1.1f);
    assert(catchThere<0 || catchThere>catchHere+.09f);
}
int main(){
    for(int fps : {60,72,90,120}){test(fps,0,-.137f);test(fps,2,.119f);}
    Run idle;
    idle.step(0,0,0,0,0);
    assert(idle.model.site(0,2)>.1f);
    for(int i=1;i<=72*80;i++)idle.step(i/72.f,0,0,0,0);
    for(auto &site:idle.model.roots)assert(site[3]<.0001f);
    Run rapid;
    for(int i=0;i<72*6;i++){
        float t=i/72.f;
        rapid.step(t,(i%72)<57?.87f:0.f,-.12f);
        if(t>1.f)assert(rapid.model.site(0,2)<.01f);
    }
    Run ash;
    for(int i=0;i<72*45;i++)ash.step(i/72.f,0,0,.91f,.8f);
    float deposited=ash.model.ash[18];
    for(int i=72*45;i<72*48;i++)ash.step(i/72.f,.94f,-.13f,.91f,.8f);
    assert(deposited>.05f && ash.model.ash[18]<.6f*deposited);
    for(int i=72*48;i<72*60;i++)ash.step(i/72.f,0,0,.91f,.8f,1.f);
    for(auto &site:ash.model.roots)assert(site[3]<.0001f);
    puts("PASS local ignition, gust suppression, short gaps, ash lift, idle burnout and fade");
}
