#pragma once
#include <cmath>

// The weather is independent of breathing. The long, low glows live
// inside the distant cloud and never modulate the exposure of the scene.
struct OffshoreCell {
    float state[4];
    explicit OffshoreCell(float time){
        float bearing=.34f+.108f*std::sin(.012f*time)+.024f*std::sin(.034f*time);
        state[0]=std::sin(bearing);state[1]=std::cos(bearing);
        float a=.5f+.5f*std::cos(.218f*time-1.10f+.68f*std::sin(.093f*time));
        float b=.5f+.5f*std::cos(.151f*time+2.10f+.47f*std::cos(.067f*time));
        state[2]=.048f+.50f*(a*a*a*a*a*a)+.29f*(b*b*b*b*b*b*b*b);
        state[3]=.061f*std::sin(.027f*time+.28f)+.018f*std::sin(.076f*time);
    }
};
