// g++ -std=c++17 direct/checks/AirColumnCheck.cpp -o airflow-test
#include "../airflow.h"
#include <cassert>
#include <cstdio>

int main(){
  still::AirColumn a;
  float t=0,v[8]={};
  auto frames=[&](int count,float force,float x=0,float y=-.12f,float z=-.94f){
    for(int k=0;k<count;k++)a.step(t+=1.f/72,force,x,y,z,v);
  };
  frames(30,0,-.34f);
  for(float x:v)assert(x==0);
  frames(5,.9f,-.34f);
  assert(v[0]<v[2] && v[2]<v[4] && v[4]<0);
  frames(75,.9f,-.34f);
  assert(v[2]<-.73f && v[3]<0);
  frames(6,.9f,.34f);
  assert(v[0]>.4f && v[4]<-.35f);
  frames(90,.9f,.34f);
  assert(v[2]>.73f && v[3]<0);
  frames(90,.9f,0,-.36f);
  assert(std::abs(v[2])<.001f && v[3]<-.8f && v[6]<-.45f);
  frames(90,.9f,0,.2f);
  assert(v[6]>.6f);
  frames(145,.9f,0,0,1.f);
  for(float x:v)assert(std::abs(x)<.001f);
  frames(90,.25f);
  assert(std::abs(v[3]+.25)<.001f);
  frames(130,0);
  for(float x:v)assert(std::abs(x)<.001f);
  frames(30,.87f);
  t+=.6f;
  frames(1,.87f);
  for(float x:v)assert(x==0);
  frames(50,.87f);
  a.reset();
  frames(1,0);
  for(float x:v)assert(x==0);
  float spot[4]={};
  auto aim=[&](float horizontal,float dx,float force){
    for(int k=0;k<65;k++)a.step(t+=1.f/72,force,horizontal,-.12f,-.986f,v,dx,-.1f,0.f,spot);
  };
  aim(-.098f,0,.62f);assert(spot[0]<-.17f&&v[2]<-.34f);
  aim(.098f,0,.62f);assert(spot[0]>.17f&&v[2]>.34f);
  assert(std::abs(std::hypot(v[2],v[3])-.62f)<.004f);
  aim(0.f,-.14f,.6f);assert(spot[0]<-.11f && spot[3]<-.1f && v[2]<-.2f);
  float saved=spot[3];
  const float warm=spot[2];
  aim(.16f,0.f,0.f);assert(spot[3]==saved && spot[2]>.17f && spot[2]<warm);
  aim(.6f,0.f,.85f);assert(std::abs(v[2])<.001f);
  a.reset();aim(0.f,0.f,.64f);assert(std::abs(spot[0])<.001f&&v[3]<-.63f);
  assert(a.quench>.95f&&a.charcoal>.73f);
  a.reset();frames(65,.26f);assert(a.quench==0.f&&a.charcoal==0.f);
  frames(12,.76f);assert(a.quench>.89f&&a.charcoal>.25f);
  float c=a.charcoal;
  frames(35,.76f);assert(a.quench>.98f&&a.charcoal>c);
  for(int n:{11,16,21}){
    frames(n,0);assert(a.quench>.98f&&a.charcoal>.56f);
    frames(19,.76f);assert(a.quench>.98f);
  }
  frames(18,0);assert(a.quench>.95f);
  frames(26,0);assert(a.quench>.20f&&a.quench<.50f);
  frames(35,0);assert(a.quench<.04f&&a.charcoal>.35f);
  frames(370,0);assert(a.charcoal<.035f);
  a.reset();aim(.6f,0.f,.95f);assert(a.quench==0&&a.charcoal==0);
  aim(.105f,0.f,.83f);assert(a.quench>.87f&&spot[3]>.15f);
  t+=.7f;frames(1,0);assert(a.quench==0&&a.charcoal==0);
  for(int hz:{60,72,90,120}){
    a.reset();
    for(int k=0;k<2*hz;k++){
      a.step(t+=1.f/hz,k<hz?.7f:0.f,0,-.12f,-.986f,v);
      if(k==hz+hz/4)assert(a.quench>.96f);
    }
    assert(a.quench<.055f && a.charcoal>.50f);
  }
  puts("PASS aimed flame collapse, retained heat, rapid gaps, relight and 60-120 Hz");
  puts("PASS quiet, slight turns, strength, leaning, residual hotspot, reversal lag, pitch, off-axis, tracking loss and recenter");
}
