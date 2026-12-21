#include "../tide_blend.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main(){
    for(bool initial:{false,true}){
        still::TideBlend b;
        b.advance(0,initial);
        assert(b.amount==float(initial));
        for(int i=1;i<=180;i++){
            const float now=i/72.f,previous=b.amount;
            b.advance(now,!initial);
            const float left=b.amount;
            assert(initial?left<=previous:left>=previous);
            assert(std::abs(left-previous)<.009f);
            b.advance(now,!initial);
            assert(left==b.amount);
        }
        assert(b.amount==float(!initial));
        b.advance(3.7f,initial);
        assert(std::abs(b.amount-.5f)<.001f);
        b.advance(3.7f,!initial);
        assert(std::abs(b.amount-.5f)<.001f);
        b.advance(5.1f,!initial);
        assert(b.amount==float(!initial));
        b.advance(.1f,initial);
        assert(b.amount==float(initial));
    }
    puts("PASS Ember Tide launch, reversal, stereo, new journey");
}
