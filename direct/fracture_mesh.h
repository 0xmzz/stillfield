#pragma once
#include "wood_motion.h"
#include <array>
#include <vector>

// The original indices still address the static ray field. Keep one side of
// each boundary on those indices, and tag the other with its source index.
// Use the actual boundary edges rather than assuming a circular cross-section.
struct FractureMesh {
  using V=WoodMotion::V;
  using Index=uint32_t;
  struct Edge{Index a,b;};
  static int logOf(int k){
    if(k==41)return 2;
    return k>=1&&k<=28&&k%10>=1&&k%10<=8?k%10-1:-1;
  }
  static bool build(std::vector<float>&v,std::vector<Index>&f,
                    std::vector<float>&c,size_t first){
    if(v.size()%12||f.size()%3||c.size()!=v.size()/3)return false;
    const size_t count=v.size()/12,original=f.size();
    if(first>=count)return false;
    std::vector<Index> copy(count);
    std::vector<Edge> rim[16];
    v.reserve(v.size()+6500*12);c.reserve(c.size()+6500*4);
    // Duplicate the axial ring, including both lips of the longitudinal
    // groove. Coincident vertices get the same displacement on both sides.
    for(Index i=Index(first);i<count;i++){
      float *p=&v[i*12];
      int j=logOf(int(p[8]));if(j<0)continue;
      int k=WoodMotion::piece(j,p[9]);
      c[i*4]=float(i);c[i*4+3]=float(k);
      for(int q=0;q<2;q++){
        float t=WoodMotion::cut(j,q);if(std::abs(p[9]-t)>1.e-5f)continue;
        V a=WoodMotion::at(j,t),dir=(WoodMotion::at(j,1)-WoodMotion::at(j,0)).unit();
        V side=dir.cross({0,1,0}).unit(),n=dir.cross(side);
        V d=WoodMotion::load(p)-a;
        float angle=std::atan2(d.dot(n),d.dot(side));
        float nick=(.0048f*std::sin(5*angle+j)+.0038f*std::sin(11*angle+q)+
                    .0026f*std::cos(19*angle+j+q))*(j>=6?.62f:1.f);
        (a+d+dir*nick).store(p);
        c[i*4+1]=float(q+1);c[i*4+3]=float(3*j+q);
        copy[i]=Index(v.size()/12);
        float temp[12];std::copy_n(p,12,temp);
        v.insert(v.end(),temp,temp+12);
        c.insert(c.end(),{float(i),float(q+1),0.f,float(3*j+q+1)});
        break;
      }
    }
    for(size_t h=0;h<original;h+=3){
      Index *idx=&f[h];
      if(idx[0]>=count||idx[1]>=count||idx[2]>=count)return false;
      if(idx[0]<first)continue;
      int j=logOf(int(v[12*idx[0]+8]));if(j<0)continue;
      float u=(v[12*idx[0]+9]+v[12*idx[1]+9]+v[12*idx[2]+9])/3.f;
      int part=WoodMotion::piece(j,u);
      for(int k=0;k<3;k++){
        Index a=idx[k];
        if(copy[a]&&int(c[4*a+3])!=part)idx[k]=copy[a];
        if(int(c[4*idx[k]+3])!=part)return false;
      }
      // Use exactly one side of the seam. The other side has identical xyz.
      for(int k=0;k<3;k++){
        Index a=idx[k],b=idx[(k+1)%3];
        if(a<count&&b<count&&copy[a]&&copy[b]&&c[4*a+1]==c[4*b+1])
          rim[2*j+int(c[4*a+1])-1].push_back({a,b});
      }
    }
    const size_t wallCount=v.size()/12;
    std::vector<Index> outer(wallCount),inner(wallCount);
    for(int j=0;j<8;j++)for(int q=0;q<2;q++){
      const auto &edges=rim[j*2+q];
      if(edges.size()!=(j==2?70u:56u))return false;
      const float t=WoodMotion::cut(j,q),radius=WoodMotion::rad[j];
      V base=WoodMotion::at(j,t),dir=(WoodMotion::at(j,1)-WoodMotion::at(j,0)).unit();
      V x=dir.cross({0,1,0}).unit(),y=dir.cross(x);
      for(int side=0;side<2;side++){
        V face=dir*(side?-1.f:1.f);
        auto add=[&](V p,V n,float r){
          Index i=Index(v.size()/12);V d=(p-base)*(.46f/radius);
          v.insert(v.end(),{p.x,p.y,p.z,n.x,n.y,n.z,.5f+d.dot(x),.5f+d.dot(y),
                            float(51+j),t,.62f+.23f*r,.95f-.32f*r});
          c.insert(c.end(),{0.f,float(q+1),r,float(j*3+q+side)});
          return i;
        };
        Index hub=add(base-face*(radius*.136f),face,0.f);
        auto rings=[&](Index i){
          if(outer[i])return;
          V p=WoodMotion::load(&v[12*i]),d=p-base;
          V radial=(d-dir*d.dot(dir)).unit();
          float phase=std::atan2(radial.dot(y),radial.dot(x));
          float rough=std::sin(13*phase+q+2*j);
          outer[i]=add(p,(face+radial*.29f).unit(),1.f);
          V mid=base+d*(.69f+.11f*rough)-face*(radius*(.088f+.056f*rough));
          inner[i]=add(mid,(face+radial*(.32f*rough)).unit(),.68f);
        };
        for(auto e:edges){
          Index a=side?copy[e.a]:e.b,b=side?copy[e.b]:e.a;
          rings(a);rings(b);
          f.insert(f.end(),{outer[a],outer[b],inner[a],inner[a],outer[b],inner[b],inner[a],inner[b],hub});
        }
      }
    }
    return v.size()/12==c.size()/4;
  }
};
