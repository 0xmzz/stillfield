#pragma once
#include <algorithm>
#include <cmath>

namespace still {
// Project the mouth onto the hearth in recentered seated coordinates.
// This is an aim estimate. The mic supplies pressure, never an azimuth.
struct AirColumn {
  struct Velocity {float x=0, z=0, lift=0;};
  Velocity base, mid, tip;
  float last=-1, center=0, height=.42f, pulse=0, heatX=0;
  // Fast removal of burning gas, slower heating of the charcoal. Kept
  // in the aimed jet so a puff directed away can't quench the whole pit.
  float quench=0, charcoal=0, sinceJet=1;

  void reset(){*this=AirColumn{};}
  void step(float now, float strength, float x, float y, float z, float *out,
            float mouthX=0.f, float mouthY=-.10f, float mouthZ=0.f, float *spot=nullptr){
    if(last<0 || now<last || now-last>.25f)reset();
    const float dt=last<0?0.f:std::min(.06f,now-last);
    last=now;
    const auto clamp=[](float v){return std::clamp(v,0.f,1.f);};
    const auto smooth=[&](float v){float a=clamp(v);return a*a*(3.f-2.f*a);};
    // Same 2.24 m distance and 0.77 m seat height as the volume renderer.
    // Pitch -0.12 rad aims through the center, not at a fixed room floor.
    const float distance=std::max(.25f,2.24f+mouthZ)/std::max(.30f,-z);
    const float u=mouthX+x*distance;
    const float v=.77f+mouthY+y*distance;
    const float aim=smooth((-z-.43f)*2.8f)*(1.f-smooth((std::abs(u)-.79f)/.51f))
                  *(1.f-smooth((std::abs(v-.42f)-.74f)/.59f));
    const float side=std::clamp(u/.365f,-1.f,1.f);
    const float pitch=std::clamp((v-.407f)/.46f,-1.f,1.f);
    const float force=clamp(strength)*aim;
    auto follow=[dt](float &a,float b,float rate){a+=(b-a)*(-std::expm1(-rate*dt));};
    // Keep the last hot patch fixed if the user looks away after blowing.
    if(force>.012f){
      follow(center,.31f*side,37.f);
      follow(height,.42f+.30f*pitch,33.f);
      follow(heatX,center,8.f+17.f*force);
    }
    follow(pulse,force,force>pulse?18.f:2.2f);
    // Provisional/unclassified onsets are below .27. Only established
    // pressure can feed the hot patch or strip a flame off the wood.
    const float feed=smooth((force-.28f)/.43f);
    follow(charcoal,feed,feed>charcoal?2.45f:.54f);
    const float loss=smooth((force-.30f+.065f*charcoal)/.38f)
                    *(1.f-.12f*side*side)*(1.f-.13f*std::max(0.f,pitch));
    sinceJet=force>.315f?0.f:std::min(1.f,sinceJet+dt);
    if(loss>=quench)follow(quench,loss,10.f+6.f*loss);
    else if(sinceJet>.30f || force>.315f)
      follow(quench,loss,sinceJet>.30f?2.1f+4.f*smooth((sinceJet-.30f)/.5f):1.6f);
    if(spot){
      spot[0]=center;spot[1]=height;
      spot[2]=clamp(.44f*pulse+charcoal*(1.f-.31f*pulse));spot[3]=heatX;
    }
    // A round jet pushes forward at center and shears out to either side.
    // Keep total horizontal speed equal for the same puff in every direction.
    const float steer=.95f*side;
    const Velocity jet{force*steer,-force*std::sqrt(1.f-steer*steer),force*pitch};
    auto mix=[dt](Velocity &a, Velocity b, float rate){
      const float k=-std::expm1(-dt*rate);
      a.x+=k*(b.x-a.x);a.z+=k*(b.z-a.z);a.lift+=k*(b.lift-a.lift);
    };
    mix(base,jet,43.f);
    mix(mid,base,16.5f);
    mix(tip,mid,7.7f);
    out[0]=base.x;out[1]=base.z;out[2]=mid.x;out[3]=mid.z;
    out[4]=tip.x;out[5]=tip.z;out[6]=mid.lift;out[7]=tip.lift;
  }
};
}
