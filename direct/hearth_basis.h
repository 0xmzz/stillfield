#pragma once

// World metres. Bits select the right, near and high sides respectively.
// This box brackets the luminous centres of the three active flame strips.
// The CPU bake and the headset's Vulkan direct rays share the same emitters.
namespace HearthBasis {
inline constexpr float source[8][3]={
    {-.235f,.356f,.145f},{.195f,.356f,.145f},{-.235f,.356f,.304f},{.195f,.356f,.304f},
    {-.235f,.521f,.145f},{.195f,.521f,.145f},{-.235f,.521f,.304f},{.195f,.521f,.304f}};
inline constexpr float offset[5][3]={
    {0.f,0.f,0.f},{.061f,.049f,.043f},{-.042f,.024f,.062f},
    {.044f,-.031f,-.059f},{-.062f,-.042f,-.043f}};

// Evaluate each source independently. Mixing positions before computing
// weights would put light between two fires even when that gap is dark.
inline void project(const float *position,float *weights){
    float t[3];
    for(int j=0;j<3;j++){
        float u=(position[j]-source[0][j])/(source[7][j]-source[0][j]);
        t[j]=u<0.f?0.f:(u>1.f?1.f:u);
    }
    for(int k=0;k<8;k++)
        weights[k]=(k&1?t[0]:1.f-t[0])*(k&2?t[2]:1.f-t[2])*(k&4?t[1]:1.f-t[1]);
}
}
