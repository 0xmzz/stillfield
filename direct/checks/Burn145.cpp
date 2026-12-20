#include "../combustion.h"
#include <cassert>
#include <cmath>
#include <cstdio>

static void valid(const Combustion &c){
  for(int i=0;i<24;i++){
    for(float x:c.parts[i]) assert(std::isfinite(x)&&x>=0.f&&x<=1.f);
    assert(c.ash[i]>=0.f&&c.ash[i]<=1.f);
    assert(c.fuelLoss[i]>=0.f&&c.fuelLoss[i]<=1.f);
    assert(c.fissure[i]>=0.f&&c.fissure[i]<=1.f);
  }
  for(float x:c.lobes) assert(std::isfinite(x)&&x>=0.f&&x<=1.f);
}

int main(){
  Combustion a,b;
  for(int k=0;k<720;k++){
    float t=k/72.f;
    float gust=k>180&&k<270?.86f:0.f;
    float target=k&1?.27f:-.27f;
    a.step(t,.72f,.36f,k>360?.4f:0.f,gust,target,0.f,.04f);
    b.step(t,.72f,.36f,k>360?.4f:0.f,gust,target,0.f,.04f);
  }
  valid(a);valid(b);
  // Two eyes consume the same clock and must see identical burn history.
  for(int i=0;i<24;i++)for(int j=0;j<4;j++)assert(a.parts[i][j]==b.parts[i][j]);
  for(int j=0;j<4;j++)assert(a.lobes[j]==b.lobes[j]);
  bool spent=false,ashBuilt=false,cracked=false;
  for(int i=0;i<24;i++){
    spent|=a.fuelLoss[i]>.01f;
    ashBuilt|=a.ash[i]>.001f;
    cracked|=a.fissure[i]>.01f;
  }
  assert(spent&&ashBuilt&&cracked);

  // A local gust changes the target lobe without corrupting the other state.
  Combustion left,right;
  for(int k=0;k<120;k++){
    left.step(k/72.f,.7f,.25f,0,.92f,-.35f,0,0);
    right.step(k/72.f,.7f,.25f,0,.92f,.35f,0,0);
  }
  assert(std::abs(left.lobes[0]-right.lobes[0])>.0001f ||
         std::abs(left.lobes[1]-right.lobes[1])>.0001f);
  valid(left);valid(right);

  // A quiet interval builds ash and char while holding the clock monotonic.
  float ash=a.ash[6], ch=a.parts[6][1];
  for(int k=721;k<3600;k++)a.step(k/72.f,.25f,0,0,0,0,0,0);
  assert(a.ash[6]>=ash && a.parts[6][1]>=ch);
  valid(a);

  // A backward clock is a deliberate session restart.
  a.step(0,0,0,0,0,0,0,0);
  assert(a.last==0.f&&a.parts[6][0]<.1f&&a.parts[6][1]==0.f&&
         a.ash[6]==0.f&&a.fuelLoss[6]==0.f);
  valid(a);
  puts("PASS burn145 deterministic history, ash lift, local gust, quiet decay and restart");
}
