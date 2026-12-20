#pragma once
#include "combustion.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include <vector>

// Joint failure, timber movement and flake trajectories in hearth space.
struct WoodMotion {
  static constexpr float endpointA[8][3] = {
      {-.430f, .101f, -.290f}, {.251f, .087f, -.390f}, {-.413f, .103f, .257f},
      {-.327f, .074f, .394f},  {.405f, .095f, .264f},  {-.401f, .153f, -.104f},
      {-.270f, .175f, .332f},  {-.364f, .070f, .290f}};
  static constexpr float endpointB[8][3] = {
      {.415f, .118f, -.139f},  {.116f, .090f, .433f},   {.332f, .164f, .162f},
      {-.092f, .338f, -.269f}, {-.227f, .362f, -.285f}, {.259f, .302f, .042f},
      {.109f, .313f, -.125f},  {.129f, .217f, .340f}};
  static constexpr float cut(int id,int joint) {
    constexpr int rings[8][2]={{11,21},{9,19},{12,22},{12,21},{10,22},{9,20},{11,21},{10,19}};
    return float(rings[id][joint]) / (id==2?34.f:31.f);
  }
  static constexpr int piece(int id,float t) {
    return 3*id + (t>cut(id,0)) + (t>cut(id,1));
  }
  // Three sections still share one continuous bark surface until their
  // joint gives way. The same piece transforms drive both eyes and emitters.
  struct V {
    float x=0,y=0,z=0;
    V operator+(V v)const{return {x+v.x,y+v.y,z+v.z};}
    V operator-(V v)const{return {x-v.x,y-v.y,z-v.z};}
    V operator*(float s)const{return {x*s,y*s,z*s};}
    float dot(V v)const{return x*v.x+y*v.y+z*v.z;}
    V cross(V v)const{return {y*v.z-z*v.y,z*v.x-x*v.z,x*v.y-y*v.x};}
    V unit()const{return *this*(1.f/std::sqrt(std::max(dot(*this),1e-10f)));}
    void store(float *p)const{p[0]=x;p[1]=y;p[2]=z;}
  };
  static V load(const float *p){return {p[0],p[1],p[2]};}
  static V at(int j,float u){return load(endpointA[j])*(1-u)+load(endpointB[j])*u;}
  static V spinBy(const float *q,V p){
    V v=load(q);
    return p+v.cross(v.cross(p)+p*q[3])*2.f;
  }
  static constexpr float rad[8]={.114f,.098f,.096f,.094f,.087f,.073f,.042f,.029f};
  float offset[24][4]{};    // translation, remaining radius fraction
  float rotation[24][4]{};  // xyzw
  float joints[8][4]{};     // 2 irreversible openings, 2 char-front intensities
  float sources[24][4]{};   // hot bark, world position and local activity
  int segment[48]{};
  float falling[48][4]{};
  float spin[48][4]{};

  void init(const float *vertices,int count,const float *tags=nullptr){
    ready=false;
    std::memset(center,0,sizeof center);
    for(auto &b:body)b=Body{};
    reset();
    if(!vertices||count<=0)return;
    int seen[8]={};
    for(int k=0;k<24;k++){
      int j=k/3,i=k%3;
      Body &b=body[k];
      b.lo=i?cut(j,i-1):0; b.hi=i==2?1:cut(j,i);
      b.pivot=at(j,.5f*(b.lo+b.hi));
      b.dir=(at(j,1)-at(j,0)).unit();
      b.top=b.pivot;
    }
    for(int i=0;i<count;i++){
      const float *v=vertices+12*i;
      int kind=int(std::lround(v[8]));
      if(kind>=31&&kind<=38){
        int j=kind-31, part=seen[j]++/21;
        if(part>=6)continue;
        int n=j*6+part;
        for(int c=0;c<3;c++)center[n][c]+=v[c];
        center[n][3]+=1;
        continue;
      }
      int j=kind==41?2:kind%10-1;
      if(j<0||j>=8)continue;
      int k=tags?int(tags[4*i+3]):piece(j,v[9]);
      if(k<0||k>=24)continue;
      auto &b=body[k];
      V p=load(v);
      b.skin.push_back(p);
      if(kind<20){
        // Pick a real, upward-facing patch near the middle of this piece.
        float d=v[9]-.5f*(b.lo+b.hi);
        float score=p.y+.021f*v[4]-4.3f*d*d;
        if(score>b.best){b.best=score;b.top=p+load(v+3)*.002f;}
      }
    }
    for(int i=0;i<48;i++){
      if(center[i][3]>0)for(int c=0;c<3;c++)center[i][c]/=center[i][3];
      segment[i]=piece(i/6,along(i/6,load(center[i])));
    }
    reset();
    ready=true;
  }
  static float along(int id,V p){
    V a=at(id,0),d=at(id,1)-a;
    return std::clamp((p-a).dot(d)/d.dot(d),0.f,1.f);
  }
  V pose(int k,V p)const{
    V a=at(k/3,along(k/3,p));
    return spinBy(rotation[k],a+(p-a)*offset[k][3])+load(offset[k]);
  }
  float transform(int id,const float *point,float *p) const {
    V v=load(point);float u=along(id,v);
    pose(piece(id,u),v).store(p);
    return u;
  }

  void step(Combustion &wood, float time, float quiet) {
    if(!std::isfinite(time))return;
    if(time<last)reset();
    if(time==last)return;
    float dt=last<0?0.f:std::clamp(time-last,0.f,.12f);
    last=time;
    if(!ready)return;
    float damage[24];
    for(int i=0;i<24;i++)
      damage[i]=.56f*wood.fuelLoss[i]+.28f*wood.fissure[i]+.16f*wood.scorch[i];
    // Vary the strength of the knots. The front sliver and dry starter
    // fail first. Hot bark on one end can't destroy the remote end.
    static constexpr float threshold[8][2]={
      {.54f,.62f},{.58f,.64f},{.475f,.415f},{.51f,.547f},
      {.613f,.49f},{.425f,.605f},{.294f,.394f},{.431f,.326f}};
    V from[48];
    for(int i=0;i<48;i++)if(falling[i][3]<0)from[i]=pose(segment[i],load(center[i]));
    for(int j=0;j<8;j++){
      for(int q=0;q<2;q++){
        int k=j*3+q;
        float stress=(q?.59f:.41f)*damage[k]+(q?.41f:.59f)*damage[k+1];
        float ratio=stress/threshold[j][q];
        joints[j][2+q]=std::max(joints[j][2+q],Combustion::ease((ratio-.64f)/.36f));
        if(ratio>=1.f && joints[j][q]==0.f)joints[j][q]=.001f;
        if(joints[j][q]>0)joints[j][q]=std::min(1.f,joints[j][q]+dt*4.8f);
      }
    }
    for(int k=0;k<24;k++){
      int j=k/3,i=k%3;
      float left=joints[j][0],right=joints[j][1];
      // The centre remains supported until both ends have failed.
      float loose=i==0?left:i==2?right:std::min(left,right);
      if(loose>0)settle(k,dt);
      pose(k,body[k].top).store(sources[k]);
      sources[k][3]=Combustion::sat(.90f*wood.parts[k][0]+.26f*wood.primed[k]+.12f*wood.parts[k][3]);
    }
    static constexpr int owner[3]={6,2,2};
    for(int k=0;k<3;k++)transform(owner[k],Combustion::sites[k],wood.roots[k]);
    for(int i=0;i<48;i++){
      int k=segment[i];
      if(falling[i][3]<0){
        float stress=damage[k];
        if(stress<.205f+.50f*noise(i,9) && !(body[k].moving&&stress>.18f))continue;
        readyAge[i]+=dt*(.19f+.81f*quiet+2.6f*wood.parts[k][3]+(body[k].moving?10.f:0.f));
        if(readyAge[i]<.21f+5.4f*noise(i,1))continue;
        release(i,k,from[i],dt);
        continue;
      }
      age[i]+=dt;
      falling[i][3]=.94f*std::exp(-.51f*age[i]);
      if(!rest[i])tumble(i,dt);
    }
  }

private:
  struct Body {
    std::vector<V> skin;
    V top,dir,pivot;
    float best=-100.f,lo=0,hi=0;
    float elapsed=0,drop=0,speed=0;
    bool moving=false,done=false;
  } body[24];
  float center[48][4]{},vel[48][3]{},last=-1.f;
  float age[48]{},readyAge[48]{},startQ[48][4]{};
  bool rest[48]{},ready=false;
  static float noise(int i, int salt) {
    uint32_t x = uint32_t(i * 374761393u + salt * 668265263u);
    x = (x ^ (x >> 13)) * 1274126177u;
    return float(x & 1023u) / 1023.f;
  }
  void reset(){
    last=-1;
    std::memset(joints,0,sizeof joints);
    std::memset(offset,0,sizeof offset);
    std::memset(rotation,0,sizeof rotation);
    for(int k=0;k<24;k++){
      offset[k][3]=rotation[k][3]=1;
      auto &b=body[k];
      b.elapsed=b.speed=b.drop=0;b.moving=b.done=false;
      b.top.store(sources[k]);sources[k][3]=0;
    }
    for(int i=0;i<48;i++){
      rest[i]=false;age[i]=readyAge[i]=0;
      for(int c=0;c<3;c++){falling[i][c]=center[i][c];spin[i][c]=0;}
      falling[i][3]=-1;spin[i][3]=1;
    }
  }
  // Estimate contact with the lower courses using short capsules along the
  // timber. Crossed logs in the original art already overlap. Never lift a
  // piece to undo that overlap or translate an intact log downwards.
  float support(int k)const{
    const Body &b=body[k];
    int j=k/3;
    float limit=1.f;
    for(int n=0;n<3;n++){
      V p=pose(k,at(j,b.lo+(b.hi-b.lo)*(.1f+.4f*n)));
      for(int i=0;i<j;i++){
        float t=along(i,p);
        int h=piece(i,t);
        V c=pose(h,at(i,t));
        if(c.y>p.y-.038f)continue;
        float reach=.84f*(rad[i]*offset[h][3]+rad[j]*offset[k][3]);
        float d2=(p.x-c.x)*(p.x-c.x)+(p.z-c.z)*(p.z-c.z);
        if(d2>=reach*reach)continue;
        // The support can catch a piece at its shoulder and let it roll.
        float gap=p.y-c.y-std::sqrt(reach*reach-d2);
        limit=std::min(limit,std::max(.024f+.017f*noise(k,19),gap));
      }
    }
    return limit;
  }
  void settle(int k,float dt){
    Body &b=body[k];
    if(b.done)return;
    const int i=k%3;
    b.moving=true;b.elapsed+=dt;
    float u=Combustion::ease(b.elapsed/(.24f+.19f*noise(k,12)));
    float s=i==0?-1.f:i==2?1.f:0.f;
    V up{0,1,0},side=b.dir.cross(up).unit();
    float roll=(.29f+.61f*noise(k,2))*(noise(k,8)>.52f?1.f:-1.f);
    float pitch=-.74f*b.dir.y+.19f*s;
    float yaw=.42f*(noise(k,13)-.5f);
    V omega=b.dir*roll+side*pitch+up*yaw;
    float angle=.5f*u*std::sqrt(omega.dot(omega));
    (omega.unit()*std::sin(angle)).store(rotation[k]);
    rotation[k][3]=std::cos(angle);
    // Ends separate along the grain. Roll the centre off the broken edges.
    float slide=(.030f+.035f*noise(k,22))*(roll>0?1.f:-1.f);
    V outward=b.dir*(s*(.023f+.013f*noise(k,4)))+side*slide;
    outward.y=0;
    V pivot=b.pivot;
    V shift=pivot-spinBy(rotation[k],pivot)+outward*u;
    shift.store(offset[k]);
    offset[k][3]=1.f-u*(.14f+.145f*noise(k,16));
    // Clamp against the lowest transformed bark vertex. Only fragments in
    // motion pay for this calculation. Keep the existing pile inside its rim.
    float low=1.f,maxR=.575f;
    V edge;
    for(V p:b.skin){
      V v=pose(k,p);
      low=std::min(low,v.y);
      float r=v.x*v.x+v.z*v.z;
      if(r>maxR*maxR){maxR=std::sqrt(r);edge={v.x,0,v.z};}
    }
    if(maxR>.575f){
      shift=shift-edge*((maxR-.575f)/maxR);
      shift.store(offset[k]);
    }
    // Fade in the bed contact for bark initially embedded in the ash.
    float floor=low-.009f;
    float limit=std::min(floor>=0?floor:floor*u,support(k));
    int n=std::max(1,int(std::ceil(dt*144.f)));
    for(int a=0;a<n;a++){
      float h=dt/n;
      b.speed+=9.81f*h;
      b.drop+=b.speed*h;
      if(b.drop>=limit){
        b.drop=limit;
        b.speed=b.speed>.52f?-.18f*b.speed:0.f;
      }
    }
    offset[k][1]-=b.drop;
    if(u>=1 && std::abs(b.drop-limit)<.0001f && std::abs(b.speed)<.01f){
      b.moving=false;b.done=true;
    }
  }
  void release(int i,int k,V prev,float dt){
    V point=pose(k,load(center[i]));
    float u=along(k/3,load(center[i]));
    V away=point-pose(k,at(k/3,u));
    V push=away*( (.26f+.30f*noise(i,0))/std::max(.011f,std::hypot(away.x,away.z)) );
    push.x-=.14f*point.x;push.z-=.14f*point.z;
    push.y=.09f+.18f*noise(i,3);
    if(dt>.0001f)push=push+(point-prev)*(1/dt);
    push.store(vel[i]);
    point.y=std::max(point.y,.016f);
    point.store(falling[i]);falling[i][3]=.94f;
    for(int c=0;c<4;c++)startQ[i][c]=spin[i][c]=rotation[k][c];
  }
  void tumble(int i, float dt) {
    float *p = falling[i], *v = vel[i];
    float ground = .016f + .022f * noise(i, 2);
    int n = std::max(1, int(std::ceil(dt * 144.f)));
    for (int k = 0; k < n; k++) {
      float h = dt / n;
      p[1] -= 4.905f * h * h;
      for (int c = 0; c < 3; c++)
        p[c] += v[c] * h;
      v[1] -= 9.81f * h;
      float radius = std::hypot(p[0], p[2]);
      if (radius > .562f) {
        float x = p[0] / radius, z = p[2] / radius;
        float impulse = 1.27f * std::max(0.f, x * v[0] + z * v[2]);
        p[0] = .562f * x;
        p[2] = .562f * z;
        v[0] -= impulse * x;
        v[2] -= impulse * z;
      }
      if (p[1] < ground) {
        p[1] = ground;
        if (v[1] > -.51f) {
          rest[i] = true;
          break;
        }
        v[1] *= -.23f;
        v[0] *= .52f;
        v[2] *= .52f;
      }
    }
    float a = age[i] * (3.2f + 8.8f * noise(i, 5)), b = 6.28f * noise(i, 6);
    spin[i][0] = std::sin(a) * std::cos(b);
    spin[i][1] = std::sin(a) * std::sin(b) * .6f;
    spin[i][2] = std::sin(a) * std::sin(b) * .8f;
    spin[i][3] = std::cos(a);
    V x=load(spin[i]),y=load(startQ[i]);
    (x*startQ[i][3]+y*spin[i][3]+x.cross(y)).store(spin[i]);
    spin[i][3]=spin[i][3]*startQ[i][3]-x.dot(y);
  }
};
