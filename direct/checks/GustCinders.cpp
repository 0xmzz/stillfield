#include "../gust_cinders.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
int active(const GustCinders &c) {
  int n = 0;
  for (const auto &p : c.position)
    n += p[3] > 0.f;
  return n;
}

float meanXVelocity(const GustCinders &c) {
  float sum = 0.f;
  int n = 0;
  for (int i = 0; i < 48; ++i)
    if (c.position[i][3] > 0.f) {
      sum += c.trail[i][0];
      ++n;
    }
  return n ? sum / n : 0.f;
}

void fillSources(float (*s)[4]) {
  for (int i = 0; i < 24; ++i) {
    s[i][0] = -.28f + .024f * float(i % 12);
    s[i][1] = .13f + .006f * float(i % 3);
    s[i][2] = -.18f + .032f * float(i / 12);
    s[i][3] = .58f + .28f * float(i % 5) / 4.f;
  }
}
}

int main() {
  float source[24][4]{};
  fillSources(source);
  float air[8]{};
  float impact[4]{};
  float facing[2]{0.f, 1.f};
  GustCinders c;

  // Microphone noise and a stopped breath do not create visible particles.
  c.step(0.f, air, impact, facing, source);
  impact[2] = .12f;
  air[0] = .08f;
  air[1] = -.05f;
  c.step(.1f, air, impact, facing, source);
  assert(active(c) == 0);

  // A real puff emits immediately and its stereo second call is idempotent.
  impact[2] = .58f;
  impact[3] = .22f;
  air[0] = .62f;
  air[1] = -.34f;
  air[6] = .10f;
  c.step(.2f, air, impact, facing, source);
  assert(active(c) == 4);
  float before[48][4];
  std::memcpy(before, c.position, sizeof(before));
  c.step(.2f, air, impact, facing, source);
  assert(std::memcmp(before, c.position, sizeof(before)) == 0);
  assert(meanXVelocity(c) > .1f);

  // The flow carries cinders, then a quiet hearth lets them die on the coal bed.
  c.step(.4f, air, impact, facing, source);
  assert(active(c) > 0);
  std::memset(air, 0, sizeof(air));
  std::memset(impact, 0, sizeof(impact));
  impact[2]=.87f; // hot coals remain after a puff, without fresh air
  for (int i = 1; i <= 160; ++i)
    c.step(.4f + i / 60.f, air, impact, facing, source);
  assert(active(c) == 0);

  // Opposite lateral puffs mirror the velocity field.
  c.reset();
  std::memset(air, 0, sizeof(air));
  impact[2] = .7f;
  air[0] = .64f;
  air[1] = -.22f;
  c.step(1.f, air, impact, facing, source);
  const float right = meanXVelocity(c);
  c.reset();
  air[0] = -.64f;
  c.step(1.f, air, impact, facing, source);
  const float left = meanXVelocity(c);
  assert(right > .1f && left < -.1f && std::abs(right + left) < .04f);

  // A rotated seat still selects hot sections and produces a cinder fan.
  c.reset();
  facing[0] = 1.f;
  facing[1] = 0.f;
  air[0] = .28f;
  air[1] = .63f;
  impact[2] = .64f;
  c.step(2.f, air, impact, facing, source);
  assert(active(c) == 4);

  // Rewinding starts a clean run rather than leaving stale embers behind.
  std::memset(air, 0, sizeof(air));
  std::memset(impact, 0, sizeof(impact));
  c.step(1.f, air, impact, facing, source);
  assert(active(c) == 0);
  puts("PASS cinder onset, directional transport, lull, stereo deduplication and reset");
}
