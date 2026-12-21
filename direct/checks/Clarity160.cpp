#include "../clarity.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
    using still::CampClarity;
    for(auto display : {CampClarity::Size{1680,1760}, {1440,1584}, {1524,1620}, {2176,2288}}){
        auto full=CampClarity::eye(display.w,display.h,0);
        assert(full.w<=1680 && full.h<=1760 && full.w<=display.w && full.h<=display.h);
        int prev=full.w+1;
        for(int i=0;i<=CampClarity::last;i++){
            const auto eye=CampClarity::eye(full.w,full.h,i);
            const auto coast=CampClarity::sea(eye.w,eye.h);
            assert(eye.w==coast.w && eye.h==coast.h);
            assert(eye.w<prev && eye.w%4==0 && eye.h%4==0);
            assert((full.w-eye.w)%2==0 && (full.h-eye.h)%2==0);
            assert(std::abs(double(eye.w)/eye.h - double(display.w)/display.h) < .004);
            prev=eye.w;
        }
    }
    const auto full=CampClarity::eye(1680,1760,0),min=CampClarity::eye(1680,1760,3);
    assert(full.w==1680 && full.h==1760 && min.w==1440 && min.h==1508);
    CampClarity c;
    assert(!c.observe(62,72));
    c.interrupt();
    assert(!c.observe(62,72) && !c.observe(71,72));
    assert(!c.observe(63,72) && c.observe(63,72) && c.tier==1);
    for(int i=0;i<5;i++)assert(!c.observe(72,72));
    assert(c.observe(72,72) && c.tier==0);
    assert(c.observe(44,72) && c.tier==1 && c.recovery==12);
    for(int i=0;i<11;i++)assert(!c.observe(72,72));
    assert(c.observe(72,72) && c.tier==0);
    for(int i=0;i<100;i++)c.observe(44,72);
    assert(c.tier==3);
    for(int i=0;i<100;i++)c.observe(36,36);
    assert(c.tier==3);
    for(int i=0;i<200;i++)c.observe(72,72);
    assert(c.tier==0);
    std::puts("PASS bounds, centered stereo rectangles, equal coast density, overload and recovery");
}
