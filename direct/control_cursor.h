#pragma once
#include <algorithm>
#include <cmath>

namespace still {
// Presentation only. No button or pinch event can be generated here.
// The four independent histories keep a parked Touch from impersonating
// a moving hand. Head motion changes the projected point, never activity.
struct ControlCursor {
  struct V {
    float x=0,y=0,z=0;
    V toward(V b,float k) const {return {x+k*(b.x-x),y+k*(b.y-y),z+k*(b.z-z)};}
    float distance2(V b) const {float a=x-b.x,c=y-b.y,d=z-b.z;return a*a+c*c+d*d;}
    bool finite() const {return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z);}
  };
  struct Ray {
    V anchor,axis,point,heading;
    float x=99,y=99;
    double seen=-100,active=-100;
    bool squeeze=false;
  } rays[4];
  struct Dot {float x=99,y=99,opacity=0;};
  int owner=-1;
  static int slot(int side,bool hand){return side+(hand?2:0);}
  static bool inside(float x,float y){return std::abs(x)<=2.75f&&std::abs(y)<=1.604f;}
  static bool tools(float x,float y){return std::abs(x-1.77f)<=.52f&&std::abs(y)<=.34f;}
  void reset(){*this=ControlCursor{};}
  void forget(int side,bool hand){
    int i=slot(side,hand);
    rays[i]=Ray{};
    if(owner==i)owner=-1;
  }
  void observe(double now,int side,bool hand,V position,V direction,float x,float y,bool squeeze){
    if(!position.finite()||!direction.finite()||!std::isfinite(x)||!std::isfinite(y))return;
    auto &r=rays[slot(side,hand)];
    const double gap=now-r.seen;
    if(gap>.18||gap<0){
      // A new tracking lock, including one over a closed fist, isn't a gesture.
      r=Ray{};
      r.anchor=r.point=position;r.axis=r.heading=direction;
    }else{
      const float k=1.f-std::exp(-float(gap)*(hand?21.f:38.f));
      r.point=r.point.toward(position,k);
      r.heading=r.heading.toward(direction,k);
      // Compare to an anchor, not frame-to-frame speed. A slow lift works
      // at any refresh rate. Tiny fluctuations around rest never accumulate.
      const float travel=hand?.025f:.014f,angle=hand?.063f:.025f;
      if(r.point.distance2(r.anchor)>travel*travel || r.heading.distance2(r.axis)>angle*angle ||
         (squeeze&&!r.squeeze)){
        r.active=now;
        r.anchor=r.point;r.axis=r.heading;
      }
    }
    r.x=x;r.y=y;r.seen=now;r.squeeze=squeeze;
  }
  static float ease(float x){x=std::clamp(x,0.f,1.f);return x*x*(3.f-2.f*x);}
  Dot display(double now,bool fireside,int pressed=-1,float downX=99,float downY=99){
    // Position stays on the actual press target through the whole hold.
    if(pressed>=0){
      owner=pressed;
      rays[pressed].active=now;
      return inside(downX,downY)?Dot{downX,downY,1}:Dot{};
    }
    int winner=-1;float best=-1;
    Dot out;
    for(int i=0;i<4;i++){
      const Ray &r=rays[i];
      float gap=float(now-r.seen),age=float(now-r.active);
      if(gap<0||gap>=.18f||age<0||r.active<0)continue;
      bool over=inside(r.x,r.y);
      // Keep the existing edge hint when just outside the control area.
      if(!over&&(std::abs(r.x)>=4.8f||std::abs(r.y)>=3.2f))continue;
      float linger=(!fireside||tools(r.x,r.y))?3.15f:2.05f;
      float fade=1.f-ease((age-linger)/.38f);
      fade*=1.f-ease((gap-.075f)/.105f);
      if(fade<.002f)continue;
      // Real input beats a ghost. Prefer the current owner on close
      // calls so two hands do not exchange the pointer on every frame.
      float score=(over?8.f:0.f)+(gap<.001f?14.f:0.f)+(owner==i?.17f:0.f)-age;
      if(score>best||winner<0){
        best=score;winner=i;
        out={std::clamp(r.x,-2.65f,2.65f),std::clamp(r.y,-1.51f,1.51f),fade};
        if(over){out.x=r.x;out.y=r.y;}
      }
    }
    owner=winner;
    return out;
  }
};
} // namespace still
