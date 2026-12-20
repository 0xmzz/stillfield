#pragma once
#include <algorithm>
#include <cmath>

// The recorded surf and resin cracks share a 64-second monotonic transport.
// The clock is independent of head pose, mic activity, breath and set number.
struct ShoreBreak {
  // RMS crests from the final stereo PCM. Height and skew capture the
  // distinct strength and travel of each group. Times are seconds.
  struct Hit {float when,energy,skew;};
  static constexpr Hit hits[]={
    {2.24f,.89f,-.11f},{11.20f,.87f,.095f},{15.62f,.60f,.135f},
    {20.80f,.92f,-.09f},{26.96f,.53f,-.14f},{33.92f,.77f,.08f},
    {38.24f,.66f,.11f},{45.20f,1.f,-.085f},{53.66f,.88f,.055f},
    {60.16f,.48f,-.13f}
  };
  float roller[4]={}; // crest distance from mean shoreline, lift, breaking weight, skew
  float wash[4]={};   // leading edge, foam, reach of damp gravel, trailing foam
  static float ease(float a,float b,float x){
    x=std::clamp((x-a)/(b-a),0.f,1.f);return x*x*(3-2*x);
  }
  static ShoreBreak at(float clock){
    ShoreBreak state;
    float run=0,foam=0,mark=0,draining=0;
    for(auto h:hits){
      float a=std::remainder(clock-h.when,64.f);
      if(a< -2.35f||a>=11.f)continue;
      float w=h.energy;
      // A low swell rises offshore before spilling. Its toe slows sharply
      // over the shallows. All hidden parameters change at zero weight.
      if(a<.99f){
        float plunge=ease(-.42f,.60f,a);
        float grow=ease(-2.35f,-.58f,a);
        float crest=grow*(1.f-ease(-.13f,.80f,a));
        state.roller[0]=.71f-(a<0?2.36f:1.55f)*a;
        state.roller[1]=(.205f+.225f*w)*crest*(1.f-.47f*plunge);
        state.roller[2]=(.52f+.48f*w)*ease(-.82f,.0f,a)*(1.f-ease(.09f,.99f,a));
        state.roller[3]=h.skew;
      }
      float peak=1.02f+.36f*w;
      float reach=.49f+.69f*w;
      float arrive=ease(-.22f,peak,a);
      float recede=ease(peak,3.98f+1.79f*w,a);
      float front=reach*arrive*(1.f-recede);
      run=std::max(run,front);
      float suds=ease(-.23f,.42f,a)*(1.f-ease(.54f,3.5f+w,a));
      foam=std::max(foam,(.43f+.57f*w)*suds);
      mark=std::max(mark,reach*arrive*(1.f-ease(peak+.23f,11.f,a)));
      draining=std::max(draining,w*ease(peak-.33f,peak+.9f,a)*(1.f-ease(2.3f,5.1f,a)));
    }
    state.wash[0]=.204f-run;
    state.wash[1]=foam;
    state.wash[2]=.204f-mark;
    state.wash[3]=draining;
    return state;
  }
};
