#include "../wood_motion.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <vector>

int main() {
  std::ifstream in("direct/wood149.bin", std::ios::binary);
  if (!in)
    in.open("wood149.bin", std::ios::binary);
  assert(in);
  unsigned count[2]{};
  in.read((char *)count, sizeof count);
  assert(count[0] > 48 * 21 && count[0] < 200000);
  std::vector<float> v(12 * count[0]);
  in.read((char *)v.data(), v.size() * sizeof(float));
  assert(in);
  WoodMotion m;
  int ref = -1;
  float refTimes[16]{};
  m.init(v.data(),count[0]);
  Combustion cold;
  for(int n=0;n<3600;n++){
    float t=n/60.f;
    cold.step(t,0,0,0,0,0,0,0);
    m.step(cold,t,0.f);
  }
  for(auto &joint:m.joints)assert(joint[0]==0&&joint[1]==0);
  for(auto &o:m.offset)assert(o[1]==0&&o[3]==1);
  // One hot joint must not bury either intact neighbour or the far end.
  Combustion one;
  one.parts[18][0]=one.parts[19][0]=1;
  one.fissure[18]=one.scorch[18]=one.fuelLoss[18]=1;
  one.fuelLoss[19]=.32f;
  for(int n=0;n<120;n++)m.step(one,n/72.f,0.f);
  assert(m.joints[6][0]>0 && m.joints[6][1]==0);
  assert(m.offset[18][3]<1 && m.offset[19][3]==1 && m.offset[20][3]==1);
  assert(m.offset[18][1]!=0 && m.offset[19][1]==0 && m.offset[20][1]==0);
  float refDrop = 0;
  for (int hz : {60, 72, 90, 120}) {
    m.init(v.data(), count[0]);
    Combustion wood;
    int n=0,early=0,broken=0;
    float broke[16]={};
    float start = m.falling[3][1];
    for (int i = 0; i <= hz * 300; i++) {
      float t = float(i) / hz;
      float quiet = std::clamp((fmodf(t, 72.f) - 46.f) / 20.f, 0.f, 1.f);
      float air = fmodf(t, 4.f) < .88f && fmodf(t, 72.f) < 43.f ? .68f : 0;
      wood.step(t, .89f, .68f, 0, air, .08f * std::sin(.4f * t), quiet, air);
      m.step(wood,t,quiet);
      float old=m.offset[18][1];
      m.step(wood,t,quiet);
      assert(m.offset[18][1]==old);
      for(int l=0;l<16;l++)if(m.joints[l/2][l%2]>0&&!broke[l]){
          broke[l]=t;broken++;
          if(hz==72)printf("  log %d joint %d broke at %.2fs\n",l/2,l%2,t);
      }
      for(int l=0;l<24;l++){
        auto &q=m.rotation[l];
        assert(std::abs(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]-1)<.0001f);
        if(m.offset[l][3]==1)assert(m.offset[l][1]==0);
        assert(std::isfinite(m.sources[l][1]));
      }
      for(int root=0;root<3;root++){
         float mapped[3];m.transform(root==0?6:2,Combustion::sites[root],mapped);
         for(int c=0;c<3;c++)assert(std::abs(mapped[c]-wood.roots[root][c])<1e-6f);
      }
      int k = 0;
      for (int j = 0; j < 48; j++) {
        const auto &p = m.falling[j], &q = m.spin[j];
        if (p[3] < 0)
          continue;
        k++;
        assert(std::hypot(p[0], p[2]) < .59f && p[1] >= .012f && p[1] < .5f);
        assert(std::abs(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3] -
                        1.f) < 1.e-5f);
      }
      assert(k >= n);
      n = k;
      if (i == hz * 72)
        early = k;
    }
    printf("%d Hz: %d then %d / 48 fallen, radius %.3f, root drop %.3fm\n", hz,
           early, n, m.offset[18][3], Combustion::sites[0][1] - wood.roots[0][1]);
    printf("%d joints broken\n",broken);
    assert(broken>9);
    for(int q=0;q<16;q++){
       if(ref>=0)assert(std::abs(broke[q]-refTimes[q])<.4f);
       else refTimes[q]=broke[q];
    }
    assert(n > early && n > 3 && m.offset[18][3] < .93f);
    if (ref >= 0) {
      assert(std::abs(n - ref) <= 1);
      assert(std::abs(refDrop - wood.roots[0][1]) < .003f);
    }
    assert(wood.roots[0][1] < Combustion::sites[0][1] - .02f);
    ref = n;
    refDrop = wood.roots[0][1];
    wood = Combustion{};
    m.step(wood, 0.f, 0.f);
    assert(std::abs(wood.roots[0][1] - Combustion::sites[0][1]) < 1.e-6f);
    assert(m.offset[0][3] == 1.f && m.falling[3][1] == start);
    for (auto &p : m.falling)
      assert(p[3] == -1.f);
  }
  puts("PASS independent joints, cold stack, wood fracture, reset, deterministic rates and bounded chips");
}
