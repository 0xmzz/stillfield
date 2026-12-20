#include "../hearth_basis.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <fstream>
#include <cstdint>
#include <vector>

// Run from the Stillfield root. No hardware needed.
int main() {
    using namespace HearthBasis;
    float w[8];
    for(int k=0;k<8;k++){
        project(source[k],w);
        for(int i=0;i<8;i++)assert(w[i]==(i==k?1.f:0.f));
    }
    for(int k=0;k<200;k++){
        float p[3]={.33f*sinf(.19f*k),.37f+.23f*cosf(.32f*k),.20f+.15f*sinf(.24f*k)};
        project(p,w);
        float sum=0,centroid[3]={};
        for(int i=0;i<8;i++){
            assert(w[i]>=0 && w[i]<=1);
            sum+=w[i];
            for(int j=0;j<3;j++)centroid[j]+=w[i]*source[i][j];
        }
        assert(fabsf(sum-1.f)<1e-5f);
        for(int j=0;j<3;j++)
            assert(fabsf(centroid[j]-std::clamp(p[j],source[0][j],source[7][j]))<1e-5f);
    }
    std::ifstream f("direct/wood149.bin",std::ios::binary);
    uint32_t nv=0,ni=0;
    f.read((char*)&nv,4);f.read((char*)&ni,4);
    assert(nv && nv<65536 && ni && ni%3==0);
    struct Vertex {float x,y,z,pad[9];};
    std::vector<Vertex> vertices(nv);
    std::vector<uint32_t> indices(ni);
    f.read((char*)vertices.data(),48*nv);f.read((char*)indices.data(),4*ni);
    assert(f);
    // A lower patch inside the raised cross log sees no floor and can
    // invalidate the entire Vulkan field. Check all 40 sample points.
    float clearance=10.f;
    for(const auto &s:source)for(const auto &d:offset){
        for(uint32_t i=0;i<ni;i+=3){
            auto a=vertices.at(indices[i]),b=vertices.at(indices[i+1]),c=vertices.at(indices[i+2]);
            float x=s[0]+d[0]-a.x,z=s[2]+d[2]-a.z;
            float det=(b.x-a.x)*(c.z-a.z)-(c.x-a.x)*(b.z-a.z);
            if(fabsf(det)<1e-10f)continue;
            float u=(x*(c.z-a.z)-z*(c.x-a.x))/det;
            float v=(z*(b.x-a.x)-x*(b.z-a.z))/det;
            if(u>=0 && v>=0 && u+v<=1)
                clearance=std::min(clearance,s[1]+d[1]-(a.y+u*(b.y-a.y)+v*(c.y-a.y)));
        }
    }
    assert(clearance>.004f);
    printf("PASS source interpolation and 40 area samples, minimum clearance %.1f mm\n",clearance*1000.f);
}
