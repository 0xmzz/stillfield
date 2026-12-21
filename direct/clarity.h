#pragma once
#include <algorithm>

namespace still {
// Render both eyes with one decision. Lower resolutions use the centre of
// the existing swapchains, never a new projection or smaller field of view.
struct CampClarity {
    struct Size { int w, h; };
    static constexpr int width=1680, height=1760, windows=90, last=3;
    int tier=0, slow=0, healthy=0, recovery=6, probation=0;

    static Size eye(int w,int h,int level) {
        // Scale relative to the runtime recommendation, including on Quest 2.
        const float k=std::min({1.f,float(width)/w,float(height)/h}) *
                      float(21-std::clamp(level,0,last))/21.f;
        return {std::max(4,int(w*k+.01f)&~3),std::max(4,int(h*k+.01f)&~3)};
    }
    static Size sea(int w,int h) { return {std::min(w,width),std::min(h,height)}; }
    void interrupt() { slow=healthy=probation=0; }
    // Count only consecutive focused windows. Leave a dead band and back
    // off after a failed promotion so detail doesn't pump every few seconds.
    bool observe(double submitted,double target) {
        if(target<60 || target>120 || submitted<=0){interrupt();return false;}
        slow=submitted<target*.965 ? slow+1 : 0;
        healthy=submitted>=target*.990 ? healthy+1 : 0;
        if(tier<last && (slow>=2 || submitted<target*.80)){
            if(probation)recovery=std::min(48,recovery*2);
            ++tier;
            interrupt();
            return true;
        }
        if(probation && --probation==0)recovery=6;
        if(tier>0 && healthy>=recovery){
            --tier;
            interrupt();
            probation=4;
            return true;
        }
        return false;
    }
};
} // namespace still
