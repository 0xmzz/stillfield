#include "../combustion.h"
#include <cassert>
#include <cstdio>
int main(){
 Combustion c;
 for(int i=0;i<240;i++)c.step(i/60.f,.35f,.2f,0,1,-.28f,0,.98f);
 assert(c.parts[6][0]>c.parts[8][0]+.25f);
 float old=c.parts[6][1], flame=c.parts[6][2];
 assert(old>0&&old>c.parts[8][1]);
 c.step(c.last,0,0,0,0,0,0,0); assert(old==c.parts[6][1]);
 for(int i=240;i<300;i++)c.step(i/60.f,.35f,.2f,.9f,0,0,0,0);
 assert(c.parts[6][2]>flame);
 for(int i=300;i<5100;i++)c.step(i/60.f,.3f,0,0,0,0,1,0);
 assert(c.parts[6][1]>=old&&c.parts[6][0]<.16f);
 for(auto &p:c.parts)for(float x:p)assert(x>=0&&x<=1);
 c.step(0,0,0,0,0,0,0,0);assert(c.parts[6][1]==0);
 puts("PASS local heating, char, relight, cooldown, stereo and restart");
}
