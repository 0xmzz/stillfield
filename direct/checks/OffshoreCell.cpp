#include "../offshore155.h"
#include <cassert>
#include <cstdio>

int main(){
    // A long session including many weather cycles and consecutive stereo samples.
    OffshoreCell prev(0);
    float lo=1.f,hi=0.f;
    for(int n=0;n<72*3600;n++){
        const float t=n/72.f;
        OffshoreCell sky(t),reflection(t);
        const auto *v=sky.state;
        for(int i=0;i<4;i++){
            assert(std::isfinite(v[i]) && v[i]==reflection.state[i]);
            assert(std::fabs(v[i]-prev.state[i])<.005f);
        }
        assert(std::fabs(v[0]*v[0]+v[1]*v[1]-1)<.00001f);
        const float azimuth=std::atan2(v[0],v[1]);
        assert(azimuth>.19f && azimuth<.48f);
        assert(v[2]>=0.f && v[2]<.85f && std::fabs(v[3])<=.08f);
        if(lo>v[2])lo=v[2];
        if(hi<v[2])hi=v[2];
        prev=sky;
    }
    assert(lo<.06f && hi>.56f);
    printf("PASS one hour of smooth offshore weather and shared sky/sea bearing\n");
}
