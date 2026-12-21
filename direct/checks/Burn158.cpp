#include "../combustion.h"
#include <cassert>
#include <cmath>
#include <cstdio>

static float maxGas(const Combustion &c) {
  float v = 0.f;
  for (int i = 0; i < 24; ++i) v = std::max(v, c.parts[i][2]);
  return v;
}

static void valid(const Combustion &c) {
  for (int i = 0; i < 24; ++i) {
    for (float x : c.parts[i]) assert(std::isfinite(x) && x >= 0.f && x <= 1.f);
    assert(c.ash[i] >= 0.f && c.ash[i] <= 1.f);
    assert(c.fuelLoss[i] >= 0.f && c.fuelLoss[i] <= 1.f);
    assert(c.fissure[i] >= 0.f && c.fissure[i] <= 1.f);
  }
  for (float x : c.lobes) assert(std::isfinite(x) && x >= 0.f && x <= 1.f);
}

int main() {
  // The initial bed has a local ignition and staggered catches rather than a
  // uniform flame sheet.  The hot contact reaches the crosswise split first.
  Combustion c;
  float first[24];
  for (float &x : first) x = -1.f;
  for (int k = 0; k < 720; ++k) {
    float t = k / 72.f;
    c.step(t, .7f, .5f, .1f, 0.f, 0.f, 0.f, 0.f);
    for (int i = 0; i < 24; ++i)
      if (first[i] < 0.f && c.parts[i][2] > .05f) first[i] = t;
  }
  valid(c);
  assert(std::abs(c.lobes[0] - c.lobes[1]) > .05f);
  assert(first[18] >= 0.f && first[6] > first[18] + .4f);
  assert(c.ash[6] > 0.f && c.parts[6][1] > 0.f && c.fissure[6] > 0.f);

  // Repeating a timestamp is idempotent, as the headset render loop may call
  // the model more than once for a stereo frame.
  float hold = c.parts[6][2];
  c.step(c.last, .7f, .5f, .1f, 0.f, 0.f, 0.f, 0.f);
  assert(c.parts[6][2] == hold);

  // A directed hard gust strips a young flame from the exposed hot contact.
  // The charbed remains available, so after the gust it is still hotter than
  // an actually cold bed under the same airflow.
  float preGust = c.parts[6][2];
  for (int k = 720; k < 900; ++k)
    c.step(k / 72.f, .7f, .5f, 0.f, 1.f, -.28f, 0.f, 0.f);
  float postGust = c.parts[6][2];
  assert(postGust < preGust * .65f);
  assert(c.parts[6][1] > 0.f);

  Combustion cold;
  // Start without the launch kindling, then remove the bed before applying
  // the same gust. This is the genuinely cold-surface control.
  cold.step(0.f, .5f, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f);
  for (int k = 1; k < 720; ++k)
    cold.step(k / 72.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f);
  for (int k = 720; k < 900; ++k)
    cold.step(k / 72.f, 0.f, 0.f, 0.f, 1.f, -.28f, 0.f, 0.f);
  assert(c.parts[6][2] > cold.parts[6][2] + .02f);
  assert(maxGas(cold) < .02f); // no fresh flames on a cold, empty bed

  // Once fuel is exhausted, heat and air may leave a warm/charred surface but
  // cannot create new combustible gas.
  Combustion spent;
  spent.parts[6][0] = 1.f;
  spent.parts[6][1] = .8f;
  spent.fuelLoss[6] = 1.f;
  for (int k = 0; k < 120; ++k)
    spent.step(k / 72.f, 1.f, 1.f, 1.f, 1.f, -.28f, 0.f, 0.f);
  assert(spent.parts[6][2] == 0.f);
  valid(spent);

  puts("PASS burn158 asymmetric ignition, staggered spread, gust quench, coal relight and spent fuel");
}
