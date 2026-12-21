#include "../render_profile.h"
#include <cassert>
#include <cstdio>
int main() {
  using namespace still;
  assert(compactRenderer("Adreno 650"));
  assert(compactRenderer("Adreno (TM) 650"));
  assert(compactRenderer(nullptr) && compactRenderer("unspecified"));
  assert(!compactRenderer("Adreno (TM) 740"));
  auto high=chooseEyeSize(false,1680,1760,4096,4096);
  assert(high.width==1680 && high.height==1760);
  auto low=chooseEyeSize(true,1440,1584,4096,4096);
  assert(low.width==1216 && low.height==1336);
  auto lowTier=CampClarity::eye(low.width,low.height,1);
  assert(lowTier.w==1156 && lowTier.h==1272);
  auto recovered=CampClarity::eye(low.width,low.height,0);
  assert(unsigned(recovered.w)==low.width && unsigned(recovered.h)==low.height);
  for(unsigned w: {600u,1440u,1920u,2500u})for(unsigned limit: {500u,1800u,2048u}){
    auto s=chooseEyeSize(true,w,w+160,limit,limit);
    assert(s.width>0 && s.height>0 && !(s.width%4) && !(s.height%4));
    assert(s.width<=limit && s.height<=limit && s.width<=1216 && s.height<=1344);
  }
  puts("PASS compact and full renderer selection and size limits");
}
