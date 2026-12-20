#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

// Small, deterministic cinder transport for the campfire.  The renderer owns
// the billboards and their occlusion.  This class only publishes a bounded set
// of physical positions, velocities and emissive weights, so it can be shared
// by both stereo eyes without advancing twice.
struct GustCinders {
  float position[48][4]{}; // xyz in hearth space, w = emissive weight
  float trail[48][4]{};    // xyz velocity in m/s, w = physical radius

  void reset() {
    std::memset(position, 0, sizeof(position));
    std::memset(trail, 0, sizeof(trail));
    std::memset(age, 0, sizeof(age));
    std::memset(life, 0, sizeof(life));

    last = -1.f;
    previousForce = 0.f;
    emissionClock = 0.f;
    cursor = 0;
  }

  // air[0..1] is the current horizontal jet, air[6] its vertical component.
  // impact is [lateral, height, strength, smoothed lateral].  facing points
  // from the pit toward the seated user.  sources contains the 24 heat-bearing
  // timber sections as xyz plus a [0,1] heat value in w.
  void step(float time, const float *air, const float *impact,
            const float *facing, const float (*sources)[4]) {
    if (!std::isfinite(time) || !air || !impact || !facing || !sources)
      return;
    if (last >= 0.f && time < last) {
      reset();
    }
    if (time == last)
      return; // the left and right eye must see one simulation state
    const float dt = last < 0.f ? 0.f : std::clamp(time - last, 0.f, .12f);
    last = time;

    const float fx = std::isfinite(air[0]) ? air[0] : 0.f;
    const float fz = std::isfinite(air[1]) ? air[1] : 0.f;
    const float fy = std::isfinite(air[6]) ? air[6] : 0.f;
    const float force = std::hypot(fx, fz);
    const float strike = std::clamp(std::isfinite(impact[2]) ? impact[2] : 0.f,
                                    0.f, 1.f);
    const float strength = std::min(force,1.f); // residual coal heat cannot launch new particles
    const float dirLen = std::max(.0001f, force);
    const float dx = fx / dirLen, dz = fz / dirLen;
    const float side = std::clamp(std::isfinite(impact[3]) ? impact[3] : 0.f,
                                  -1.f, 1.f);

    if (dt > 0.f) {
      for (int i = 0; i < 48; ++i) {
        float &glow = position[i][3];
        if (!(glow > 0.f))
          continue;
        float *p = position[i], *v = trail[i];
        const float q = age[i] / std::max(.1f, life[i]);
        const float wind = std::min(1.f, strength * 1.7f);
        // A gust bends an already detached ember over time.  The slight
        // cross-wind curl prevents a straight, repeated particle ribbon.
        const float curl = .13f * std::sin(time * (1.7f + .3f * hash(i, 2)) +
                                            hash(i, 4) * 6.28f);
        const float wx = fx * (.65f + .75f * wind) - dz * curl;
        const float wz = fz * (.65f + .75f * wind) + dx * curl;
        v[0] += (wx - v[0]) * std::clamp(dt * (1.8f + 2.4f * wind), 0.f, 1.f);
        v[2] += (wz - v[2]) * std::clamp(dt * (1.8f + 2.4f * wind), 0.f, 1.f);
        v[1] += (-3.35f + .52f * std::max(0.f, fy)) * dt;
        p[0] += v[0] * dt;
        p[1] += v[1] * dt;
        p[2] += v[2] * dt;
        age[i] += dt;
        if (p[1] <= .018f) {
          p[1] = .018f;
          if (v[1] < 0.f)
            v[1] *= -.16f;
          v[0] *= .55f;
          v[2] *= .55f;
          age[i] += dt * 1.5f;
        }
        const float fade = std::exp(-dt * (0.52f + 1.25f * q +
                                           1.4f * (p[1] <= .019f)));
        glow *= fade;
        if (age[i] >= life[i] || glow < .012f) {
          glow = 0.f;
          trail[i][3] = 0.f;
        }
      }
    }

    const bool puff = strength >= .30f;
    const bool onset = puff && previousForce < .30f;
    if (puff) emissionClock += dt*(.66f+.85f*strength);
    else emissionClock=0;
    // A pressure onset is the visually important event.  Sustained airflow
    // may add occasional cinders, while pauses and microphone noise do not.
    int count = onset ? (strength<.42f?3:4) : (puff && emissionClock>=.12f ? 1+int(3.f*strength) : 0);
    if (count > 0)
      emissionClock = onset ? 0.f : emissionClock-.12f;
    for (int n = 0; n < count; ++n) {
      int slot = inactiveSlot();
      if (slot < 0)
        break;
      const int src = chooseSource(sources, cursor, dx, dz, .62f*impact[0]+.38f*side, facing);
      if (src < 0)
        break;
      const float heat = std::clamp(sources[src][3], 0.f, 1.f);
      float *p = position[slot], *v = trail[slot];
      const float jitter = hash(slot + cursor, 1);
      p[0] = sources[src][0] + .011f * std::sin(jitter * 19.f);
      p[1] = sources[src][1] + .008f + .018f * hash(slot + cursor, 3);
      p[2] = sources[src][2] + .011f * std::cos(jitter * 17.f);
      p[3] = std::clamp(.24f + .64f * heat, .12f, .92f) *
             std::clamp(.55f + .82f * strength, .35f, 1.f);
      const float speed = .18f + .70f * strength + .49f * hash(slot, 6);
      const float lateral = (hash(slot, 7) - .5f) * .17f + .10f * side;
      v[0] = dx * speed - dz * lateral;
      v[1] = .39f + .55f * strength + (.48f+.51f*strike) * hash(slot, 8) + .15f * std::max(0.f, fy);
      v[2] = dz * speed + dx * lateral;
      v[3] = .0042f + .0055f * hash(slot, 9);
      age[slot] = 0.f;
      life[slot] = .78f + 1.15f * hash(slot, 10) + .35f * heat;

      ++cursor;
    }
    previousForce = force;
  }

private:
  float age[48]{}, life[48]{};
  float last = -1.f, previousForce = 0.f, emissionClock = 0.f;
  int cursor = 0;

  static float hash(int i, int salt) {
    std::uint32_t x = std::uint32_t(i * 374761393u + salt * 668265263u + 0x9e3779b9u);
    x = (x ^ (x >> 13)) * 1274126177u;
    return float(x & 1023u) / 1023.f;
  }

  int inactiveSlot() const {
    for (int i = 0; i < 48; ++i)
      if (!(position[i][3] > 0.f))
        return i;
    int oldest = 0;
    for (int i = 1; i < 48; ++i)
      if (age[i] > age[oldest])
        oldest = i;
    return oldest;
  }

  static int chooseSource(const float (*sources)[4], int n, float dx, float dz,
                          float side, const float *facing) {
    int best = -1;
    float bestScore = .027f;
    const float nearX = -facing[0], nearZ = -facing[1];
    for (int i = 0; i < 24; ++i) {
      const float heat = std::clamp(sources[i][3], 0.f, 1.f);
      if (heat < .18f)
        continue;
      const float r = std::hypot(sources[i][0], sources[i][2]);
      const float nx = r > .01f ? sources[i][0] / r : 0.f;
      const float nz = r > .01f ? sources[i][2] / r : 0.f;
      const float aimed = std::max(0.f, nx * dx + nz * dz);
      const float userSide = .5f + .5f * (nx * nearX + nz * nearZ);
      const float offset=sources[i][0]*facing[1]-sources[i][2]*facing[0]-side;
      const float hit=std::exp(-36.f*offset*offset);
      const float score=heat*(.15f+.85f*hit)*(.74f+.18f*aimed+.08f*userSide)*
                        (.37f+.81f*hash(i+89*n,21));
      if (score > bestScore) {
        bestScore = score;
        best = i;
      }
    }
    return best;
  }
};
