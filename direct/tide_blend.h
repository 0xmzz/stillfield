#pragma once
#include <algorithm>
namespace still {
// Render-thread only. Both eyes see one timestamp. Reversing a selection
// mid-fade starts from the current amount, never touches the session clock.
struct TideBlend {
    float stamp=-1, position=0, amount=0;
    void advance(float now,bool tide){
        const float target=tide?1.f:0.f;
        if(stamp<0 || now<stamp)position=target;
        else{
            const float distance=(now-stamp)/2.4f;
            position+=std::clamp(target-position,-distance,distance);
        }
        stamp=now;
        amount=position*position*(3.f-2.f*position);
    }
};
}
