#include "../shore_break.h"
#include <cassert>
#include <cstdio>

int main(){
    for(const auto& hit:ShoreBreak::hits){
        auto at=[&](float dt){return ShoreBreak::at(hit.when+dt);};
        auto approach=at(-.6f),crash=at(0.f),peak=at(1.02f+.36f*hit.energy),ebb=at(3.43f);
        assert(approach.roller[0]>crash.roller[0] && crash.roller[1]>.19f);
        assert(crash.roller[2]>.73f && crash.roller[2]>approach.roller[2]);
        assert(peak.roller[1]==0 && peak.wash[1]>.55f);
        assert(fabsf(peak.wash[0]-(.204f-.49f-.69f*hit.energy))<.0001f);
        assert(crash.wash[0]>peak.wash[0] && ebb.wash[0]>peak.wash[0]);
        assert(ebb.wash[2]<ebb.wash[0] && ebb.wash[3]>.1f);
    }
    auto last=ShoreBreak::at(-.01f);
    for(int tick=0;tick<=6400;tick++){
        auto cur=ShoreBreak::at(tick*.01f),next=ShoreBreak::at(tick*.01f+64.f);
        for(int i=0;i<4;i++){
            assert(fabsf(cur.wash[i]-next.wash[i])<.0001f);
            assert(fabsf(cur.wash[i]-last.wash[i])<.03f);
        }
        for(int i:{1,2}){
            assert(fabsf(cur.roller[i]-next.roller[i])<.0001f);
            assert(fabsf(cur.roller[i]-last.roller[i])<.03f);
        }
        assert(cur.wash[2]<=cur.wash[0]+.00001f);
        last=cur;
    }
    puts("PASS 10 breakers, run-up, wet gravel, backwash and continuous 64s wrap");
}
