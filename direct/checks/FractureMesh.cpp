#include "../fracture_mesh.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <map>
#include <array>
using Pt=std::array<int,3>;
using Edge=std::pair<Pt,Pt>;
int main(){
  std::vector<float> v;
  std::vector<uint32_t> f;
  auto load=[&](const char *name){
    std::ifstream in(name,std::ios::binary);
    uint32_t n[2];in.read((char*)n,sizeof n);assert(in);
    int h=v.size(),a=f.size();
    v.resize(h+12*n[0]);f.resize(a+n[1]);
    in.read((char*)&v[h],48*n[0]);in.read((char*)&f[a],4*n[1]);assert(in);
    for(size_t i=a;i<f.size();i++)f[i]+=h/12;
  };
  load("direct/pit144.bin");size_t first=v.size()/12;
  load("direct/wood149.bin");size_t orig=v.size()/12;
  std::vector<float> c(v.size()/3);
  assert(FractureMesh::build(v,f,c,first));
  printf("%zu original, %zu vertices, %zu triangles\n",orig,v.size()/12,f.size()/3);
  WoodMotion m;
  m.init(v.data()+12*first,int(v.size()/12-first),c.data()+first*4);
  Combustion w;
  for(int i=0;i<24;i++)w.fuelLoss[i]=w.scorch[i]=w.fissure[i]=1;
  for(int i=0;i<144;i++)m.step(w,i/72.f,0.f);
  int caps[8][2][2]={};
  std::map<Edge,int> borders[24];
  auto key=[&](unsigned i){
    auto a=WoodMotion::load(&v[12*i]);
    return Pt{int(lround(a.x*1e5)),int(lround(a.y*1e5)),int(lround(a.z*1e5))};
  };
  for(size_t i=0;i<f.size();i+=3){
    uint32_t a=f[i];
    int kind=int(v[a*12+8]);
    if(a<first||(kind>=31&&kind<=38))continue;
    int k=int(c[a*4+3]);assert(k>=0&&k<24);
    if(kind>=51){
      int q=int(c[a*4+1])-1;assert(q==0||q==1);
      int side=k%3-q;assert(side==0||side==1);
      caps[k/3][q][side]++;
    }
    for(int h=0;h<3;h++){
      auto x=f[i+h],y=f[i+(h+1)%3];
      assert(int(c[x*4+3])==k);
      assert(c[x*4]<orig);
      if(kind<51)assert(c[x*4]>=first);
      auto p=m.pose(k,WoodMotion::load(&v[12*x]));
      assert(std::isfinite(p.y)&&p.y>=-.00001f&&std::hypot(p.x,p.z)<.579f);
      if(c[x*4+1]>0&&c[x*4+1]==c[y*4+1]&&
        (kind<51||(c[x*4+2]==1.f&&c[y*4+2]==1.f))){
        auto ex=key(x),ey=key(y);if(ey<ex)std::swap(ex,ey);
        borders[k][{ex,ey}]+=kind>=51?1:-1;
      }
    }
  }
  for(auto &b:borders){assert(!b.empty());for(auto &a:b)assert(a.second==0);}
  for(int j=0;j<8;j++)for(auto &q:caps[j])for(auto n:q)assert(n==(j==2?70:56)*3);
  puts("PASS all 32 faces meet the bark and groove, no triangle bridges, floor and ring contact");
}
