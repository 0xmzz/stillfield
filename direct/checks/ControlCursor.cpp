#include "../control_cursor.h"
#include <cassert>
#include <cstdio>

using still::ControlCursor;
using V=ControlCursor::V;
static void check(int hz){
  ControlCursor c;
  const V fwd{0,0,-1};
  auto sample=[&](int side,bool hand,double t,float x,float y,float lift,bool pressed=false){
    float j=.003f*std::sin(31.f*t);
    c.observe(t,side,hand,{.22f+j,lift,-.3f},{j,j,-1},x,y,pressed);
  };
  // Projected coordinates move with the viewer. Small physical tracking
  // noise under a stationary hand or controller must never open the HUD.
  for(int n=0;n<6*hz;n++){
    float t=float(n)/hz;
    sample(0,true,t,1.77f,0,0);
    sample(1,false,t,1.77f*std::cos(t),.1f,0);
    assert(c.display(t,true).opacity==0);
  }
  for(int n=0;n<hz;n++){
    double t=6.+double(n)/hz;
    sample(0,true,t,1.77f,0,.098f*n/hz);
    sample(1,false,t,0,0,0);
    if(n>hz/2)assert(c.display(t,true).x==1.77f);
  }
  float prev=1;bool fading=false;
  for(int n=0;n<=4*hz;n++){
    double t=7.+double(n)/hz;
    sample(0,true,t,1.77f,0,.098f);
    auto dot=c.display(t,true);
    if(n<2*hz)assert(dot.opacity==1);
    if(dot.opacity>0&&dot.opacity<1)fading=true;
    assert(dot.opacity<=prev);prev=dot.opacity;
  }
  assert(fading&&prev==0);
  // A partial trigger wakes display without requiring the selection threshold.
  sample(1,false,11.,.7f,0,0);
  sample(1,false,11.02,.7f,0,0,true);
  assert(c.display(11.02,true).x==.7f);
  for(int n=0;n<6*hz;n++){
    double t=11.04+double(n)/hz;
    sample(1,false,t,.7f,0,0,true);
    sample(0,true,t,1.2f,0,.07f*std::cos(5*t));
    auto d=c.display(t,true,1,.62f,.35f);
    assert(d.x==.62f&&d.y==.35f&&d.opacity==1);
  }
  // The Campfire Tools target needs a deliberate hover dwell. A quick pass
  // and stationary jitter never expose or arm it.
  c.reset();
  for(int n=0;n<8;n++){
    double t=12.+n*.02;
    sample(0,true,t,1.77f+.008f*std::sin(float(n)),.02f*std::cos(float(n)),.0f);
    assert(!c.display(t,true).toolsReady);
  }
  sample(0,true,12.16,1.77f,0,0,true);
  assert(!c.toolsReady(12.16,0,true,1.77f,0));
  assert(!c.display(12.16,true,2,1.77f,0).toolsReady);
  sample(0,true,12.18,1.77f,0,.16f);
  assert(!c.display(12.18,true).toolsReady);
  sample(0,true,12.28,1.77f,0,.16f);
  assert(!c.display(12.28,true).toolsReady);
  sample(0,true,12.35,1.77f,0,.16f);
  assert(!c.toolsReady(12.35,0,true,1.77f,0)); // not yet drawn
  assert(c.display(12.35,true).toolsReady);
  sample(0,true,12.38,1.77f,0,.16f,true);
  assert(c.toolsReady(12.38,0,true,1.77f,0));
  assert(c.display(12.38,true,2,1.77f,0).toolsReady);
  assert(!c.toolsReady(12.38,0,false,1.77f,0));
  c.reset();
  // Tracking loss and a closed-hand reacquisition restart the dwell.
  sample(0,true,13.00f,1.77f,0,0);
  sample(0,true,13.22f,1.77f,0,0);
  assert(!c.display(13.22,true).toolsReady);
  sample(0,true,13.23f,1.77f,0,.20f);
  sample(0,true,13.35f,1.77f,0,0);
  assert(!c.display(13.35,true).toolsReady);
  sample(0,true,13.39f,1.77f,0,0);
  auto dwellDot=c.display(13.39f,true);
  assert(dwellDot.toolsReady);
  sample(0,true,13.40f,1.77f,0,0,true);
  assert(c.toolsReady(13.40,0,true,1.77f,0));
  c.reset();
  // Turning Touch without translating also reveals the pointer.
  c.observe(0,0,false,{},fwd,0,0,false);
  c.observe(.05,0,false,{},{.12f,0,-.99f},.45f,.13f,false);
  assert(c.display(.05,true).opacity==1);
  assert(c.display(.10,true).opacity==1);
  assert(c.display(.18,true).opacity<1);
  assert(c.display(.25,true).opacity==0);
  // A closed hand reacquired after a dropout remains dormant.
  sample(0,true,.26,1.77f,0,.26f,true);
  assert(c.display(.26,true).opacity==0);
  sample(0,true,.29,1.77f,0,.26f,false);
  sample(0,true,.32,1.77f,0,.26f,true);
  assert(c.display(.32,true).opacity==1);
  c.forget(0,true);
  assert(c.display(.32,true).opacity==0);
  // Edge guidance is visual only, the press is not clamped onto Tools.
  sample(1,true,.33,3.8f,0,0);
  sample(1,true,.41,3.8f,0,.17f);
  assert(c.display(.41,true).x==2.65f);
  assert(c.display(.41,true,3,3.8f,0).opacity==0);
  c.reset();
  assert(c.display(.42,false).opacity==0);
}
int main(){
  for(int hz:{60,72,90,120})check(hz);
  puts("PASS controller rest, jitter, head motion, slow lift, idle fade, trigger, hand ownership, holds, loss and reacquisition");
}
