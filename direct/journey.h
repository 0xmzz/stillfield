#pragma once
#include <algorithm>
#include <cmath>

namespace still {
// Time only selects the backdrop. Neither a hold nor a loud breath advances it.
struct Journey {
  static constexpr float step = 44.f, blend = 8.f;
  static constexpr int off = -1, automatic = 0, ocean = 1, bloom = 2, dawn = 3, lake = 4, camp = 5;
  int choice = off;
  double epoch = 0, selected = 0, sweep = 0;
  float previous[3] = {};
  static float ease(float x) {
    x=std::clamp(x,0.f,1.f);
    return x*x*(3.f-2.f*x);
  }
  void weights(double now,float *out) const {
    float w[3] = {};
    if (choice == automatic) {
      double age=std::fmod(std::max(0.,now-sweep),3.*step);
      int scene=static_cast<int>(age/step);
      float b=ease((static_cast<float>(age-scene*step)-(step-blend))/blend);
      w[scene]=1-b;
      w[(scene+1)%3]=b;
    } else if (choice>=ocean && choice<=dawn) {
      w[choice-1]=1;
    }
    float mix=ease(static_cast<float>(now-selected)/2.8f);
    for(int i=0;i<3;i++) out[i]=previous[i]*(1-mix)+w[i]*mix;
  }
  void select(int mode,double now) {
    if(mode==choice)return;
    if(mode<0 || mode>camp){*this=Journey{};return;}
    if(choice==off) epoch=now;
    weights(now, previous);
    if(mode==automatic)sweep=now;
    choice=mode;selected=now;
  }
  float elapsed(double now)const {
    return choice==off?-1.f:static_cast<float>(std::max(0.,now-epoch));
  }
};
}
