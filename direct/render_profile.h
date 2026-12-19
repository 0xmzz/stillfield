#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace still {
// Keep unknown GPUs on the lower load profile. Match both Adreno (TM) 740
// and Adreno 740 without relying on the headset's marketing name.
inline bool compactRenderer(const char* gpu){
  return !gpu || !std::strstr(gpu,"Adreno") || !std::strstr(gpu,"740");
}

struct EyeSize {uint32_t width,height;};
inline EyeSize chooseEyeSize(bool compact,uint32_t w,uint32_t h,uint32_t mw,uint32_t mh){
  const auto rounded=[](uint32_t v,uint32_t limit){
    const auto x=std::min(v,limit);
    return x<4u?x:(x&~3u);
  };
  if(compact){
    const double scale=std::min({.86,1216./std::max(1u,w),1344./std::max(1u,h),
      double(mw)/std::max(1u,w),double(mh)/std::max(1u,h)});
    return {rounded(std::max(4u,uint32_t(w*scale)),mw),rounded(std::max(4u,uint32_t(h*scale)),mh)};
  }
  const auto high=[](uint32_t v,uint32_t limit,uint32_t cap){
    return std::min(limit,std::max(v,std::min({(v*106u/100u)&~3u,limit,cap})));
  };
  return {high(w,mw,1848),high(h,mh,1936)};
}
}
