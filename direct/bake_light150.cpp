// Offline diffuse transport bake for Campfire 1.50.
//
// This is deliberately a small, dependency-free baker.  It consumes the same
// position/normal/index streams used by the Quest ray-query pass and writes a
// low-frequency one-bounce field. The headset separately traces shadow
// visibility at startup. Run in direct/ with the two current meshes.
#include "hearth_basis.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <limits>
#include <numeric>
#include <string>
#include <vector>

namespace {
constexpr int W = 256, H = 512, CELLS = W * H;
constexpr float PI = 3.14159265358979323846f;
constexpr float EPS = 0.0028f;
struct V {
  float p[3], n[3];
  int material;
};
struct Tri {
  uint32_t a, b, c;
  float lo[3], hi[3];
};
struct Node {
  float lo[3], hi[3];
  int left = -1, right = -1, begin = 0, end = 0;
};
std::vector<V> verts;
std::vector<Tri> tris;
std::vector<int> order;
std::vector<Node> nodes;

static float dot3(const float *a, const float *b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
static void cross3(const float *a, const float *b, float *r) {
  r[0] = a[1] * b[2] - a[2] * b[1];
  r[1] = a[2] * b[0] - a[0] * b[2];
  r[2] = a[0] * b[1] - a[1] * b[0];
}
static float len3(const float *a) { return std::sqrt(dot3(a, a)); }
static void norm3(float *a) {
  float l = len3(a);
  if (l > 1e-8f) {
    a[0] /= l;
    a[1] /= l;
    a[2] /= l;
  }
}
static void bounds(int b, int e, float *lo, float *hi) {
  for (int k = 0; k < 3; k++) {
    lo[k] = std::numeric_limits<float>::max();
    hi[k] = -lo[k];
  }
  for (int i = b; i < e; i++) {
    const Tri &t = tris[order[i]];
    for (int k = 0; k < 3; k++) {
      lo[k] = std::min(lo[k], t.lo[k]);
      hi[k] = std::max(hi[k], t.hi[k]);
    }
  }
}
static int build(int b, int e) {
  Node n{};
  n.begin = b;
  n.end = e;
  bounds(b, e, n.lo, n.hi);
  int id = (int)nodes.size();
  nodes.push_back(n);
  if (e - b <= 8)
    return id;
  float span[3] = {n.hi[0] - n.lo[0], n.hi[1] - n.lo[1], n.hi[2] - n.lo[2]};
  int ax = span[1] > span[0] ? 1 : 0;
  if (span[2] > span[ax])
    ax = 2;
  int m = (b + e) / 2;
  std::nth_element(order.begin() + b, order.begin() + m, order.begin() + e,
                   [&](int x, int y) {
                     float axx = (tris[x].lo[ax] + tris[x].hi[ax]);
                     float ayy = (tris[y].lo[ax] + tris[y].hi[ax]);
                     return axx < ayy;
                   });
  nodes[id].left = build(b, m);
  nodes[id].right = build(m, e);
  return id;
}
static bool box(const Node &n, const float *o, const float *d, float maxT) {
  float t0 = 0, t1 = maxT;
  for (int k = 0; k < 3; k++) {
    if (std::abs(d[k]) < 1e-10f) {
      if (o[k] < n.lo[k] || o[k] > n.hi[k])
        return false;
      continue;
    }
    float inv = 1.f / d[k];
    float a = (n.lo[k] - o[k]) * inv, b = (n.hi[k] - o[k]) * inv;
    if (inv < 0)
      std::swap(a, b);
    t0 = std::max(t0, a);
    t1 = std::min(t1, b);
    if (t1 < t0)
      return false;
  }
  return true;
}
static bool hitTri(const Tri &t, const float *o, const float *d, float &tt,
                   float &u, float &v) {
  const float *A = verts[t.a].p, *B = verts[t.b].p, *C = verts[t.c].p,
              e1[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]},
              e2[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]};
  float p[3];
  cross3(d, e2, p);
  float det = dot3(e1, p);
  if (std::fabs(det) < 1e-8f)
    return false;
  float inv = 1.f / det, q[3] = {o[0] - A[0], o[1] - A[1], o[2] - A[2]};
  u = dot3(q, p) * inv;
  if (u < 0 || u > 1)
    return false;
  float r[3];
  cross3(q, e1, r);
  v = dot3(d, r) * inv;
  if (v < 0 || u + v > 1)
    return false;
  tt = dot3(e2, r) * inv;
  return tt > EPS;
}
static int ray(const float *o, const float *d, float &tt, float &u, float &v) {
  int best = -1;
  int st[96], sp = 0;
  st[sp++] = 0;
  while (sp) {
    const Node &n = nodes[st[--sp]];
    if (!box(n, o, d, tt))
      continue;
    if (n.left < 0) {
      for (int i = n.begin; i < n.end; i++) {
        int id = order[i];
        float h, a, b;
        if (hitTri(tris[id], o, d, h, a, b) && h < tt) {
          tt = h;
          u = a;
          v = b;
          best = id;
        }
      }
    } else {
      st[sp++] = n.left;
      st[sp++] = n.right;
    }
  }
  return best;
}
static uint32_t hash32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}
static float uni(uint32_t x) { return (hash32(x) & 0xffffffu) / 16777216.f; }
static bool readMesh(const std::string &fn, bool timber) {
  std::ifstream f(fn, std::ios::binary);
  if (!f)
    return false;
  uint32_t nv, ni;
  f.read((char *)&nv, 4);
  f.read((char *)&ni, 4);
  if (!f || !nv || !ni || ni % 3 || nv + verts.size() > 65536 || ni > 650000)
    return false;
  size_t base = verts.size();
  for (uint32_t i = 0; i < nv; i++) {
    V v{};
    float pad[12];
    f.read((char *)pad, 48);
    if (!f)
      return false;
    for (int k = 0; k < 3; k++) {
      v.p[k] = pad[k];
      v.n[k] = pad[3 + k];
    }
    norm3(v.n);
    v.material = int(std::round(pad[8]));
    if (timber && v.material <= 0)
      return false;
    verts.push_back(v);
  }
  for (uint32_t i = 0; i < ni; i += 3) {
    uint32_t x[3];
    f.read((char *)x, 12);
    if (!f || x[0] >= nv || x[1] >= nv || x[2] >= nv)
      return false;
    Tri t{};
    t.a = uint32_t(base + x[0]);
    t.b = uint32_t(base + x[1]);
    t.c = uint32_t(base + x[2]);
    for (int k = 0; k < 3; k++) {
      t.lo[k] = std::min({verts[t.a].p[k], verts[t.b].p[k], verts[t.c].p[k]}) -
                .0005f;
      t.hi[k] = std::max({verts[t.a].p[k], verts[t.b].p[k], verts[t.c].p[k]}) +
                .0005f;
    }
    tris.push_back(t);
  }
  return true;
}
using Flux = std::array<float, 8>;
constexpr int GROUND = 256 * 256;
constexpr int RAYS = 384;
std::vector<Flux> direct;

// Material classes are stored in the mesh. Chips, stone, charred edges,
// split timber and bark reflect different fractions of the incident light.
float albedo(int kind) {
  if (kind < 0)
    return .18f;
  if (kind == 0)
    return .31f;
  if (kind >= 31)
    return .058f;
  return kind >= 11 ? .245f : .152f;
}
V receiver(int i) {
  if (i >= GROUND)
    return verts[i - GROUND];
  return {{((i & 255) + .5f) / 64.f - 2.f, 0.f, ((i >> 8) + .5f) / 64.f - 2.f},
          {0.f, 1.f, 0.f},
          -1};
}
Flux reflect(const V &v) {
  Flux result{};
  float o[3];
  for (int c = 0; c < 3; c++)
    o[c] = v.p[c] + EPS * v.n[c];
  for (int k = 0; k < 8; k++) {
    for (auto &delta : HearthBasis::offset) {
      float d[3];
      for (int c = 0; c < 3; c++)
        d[c] = HearthBasis::source[k][c] + delta[c] - o[c];
      float r = len3(d);
      if (r < EPS)
        continue;
      for (float &x : d)
        x /= r;
      float cosine = dot3(v.n, d);
      if (cosine <= 0)
        continue;
      float u, vv, limit = r - .001f;
      if (ray(o, d, limit, u, vv) < 0)
        result[k] += cosine / (1.f + 3.7f * r * r);
    }
    result[k] *= albedo(v.material) * .2f;
  }
  return result;
}

struct Gather {
  Flux sum{};
  float open = 0, sky = 0, ember = 0, wood = 0;
  void add(int i, float weight, bool timber) {
    for (int k = 0; k < 8; k++) {
      float a = weight * direct[i][k];
      sum[k] += a;
      if (timber)
        wood += a;
    }
  }
  void floor(float x, float z) {
    // The spaces between the chips expose the hot ash below them.
    // Only the first unobstructed hit can contribute to this view factor.
    ember += .34f * std::max(0.f, 1.f - 3.65f * (x * x + z * z));
    x = x * 64 + 127.5f;
    z = z * 64 + 127.5f;
    if (x < 0 || x >= 255 || z < 0 || z >= 255)
      return;
    int cell = int(z) * 256 + int(x);
    float a = x - int(x), b = z - int(z);
    add(cell, (1 - a) * (1 - b), false);
    add(cell + 1, a * (1 - b), false);
    add(cell + 256, (1 - a) * b, false);
    add(cell + 257, a * b, false);
  }
  void sample(const float *o, const float *d) {
    float h = d[1] < -1.e-6f ? std::max(.0f, -o[1] / d[1]) : 1.e6f;
    float u = 0, v = 0;
    int id = ray(o, d, h, u, v);
    // Only close neighbours occlude the contact term. Distant stones
    // still mask the sky. The floor is a separate, opaque receiver.
    open += 1.f - .0144f / (.0144f + h * h);
    if (id < 0) {
      if (d[1] >= 0.f)
        sky += 1.f;
      else if (h > 0)
        floor(o[0] + h * d[0], o[2] + h * d[2]);
      return;
    }
    const Tri &t = tris[id];
    const V &a = verts[t.a], &b = verts[t.b], &c = verts[t.c];
    float w = 1 - u - v;
    if (w * dot3(a.n, d) + u * dot3(b.n, d) + v * dot3(c.n, d) >= 0)
      return;
    // With cosine-weighted rays the Lambertian cosine / pi cancels
    // the sampling density. Albedo belongs to the hit, applied once.
    bool timber = a.material > 0 && a.material != 40;
    add(GROUND + t.a, w, timber);
    add(GROUND + t.b, u, timber);
    add(GROUND + t.c, v, timber);
    if (a.material == 40) {
      float x = o[0] + d[0] * h, z = o[2] + d[2] * h;
      ember += std::max(0.f, 1.f - 2.65f * (x * x + z * z));
    }
  }
};

uint8_t pack(float x) {
  return uint8_t(std::lround(255 * std::clamp(x, 0.f, 1.f)));
}
void gather(int cell, uint8_t *out) {
  V v = receiver(cell);
  float axis[3] = {0, 1, 0}, t[3], b[3], o[3];
  if (std::abs(v.n[1]) > .9f) {
    axis[0] = 1;
    axis[1] = 0;
  }
  cross3(axis, v.n, t);
  norm3(t);
  cross3(v.n, t, b);
  for (int i = 0; i < 3; i++)
    o[i] = v.p[i] + EPS * v.n[i];
  Gather g;
  // Rotate the quasi-uniform disk independently at every point.
  float turn = uni(cell) * 2.f * PI;
  for (int j = 0; j < RAYS; j++) {
    float r2 = (j + .5f) / RAYS, angle = turn + 2.39996323f * j;
    float x = std::sqrt(r2) * std::cos(angle),
          y = std::sqrt(r2) * std::sin(angle);
    float z = std::sqrt(1 - r2), d[3];
    for (int i = 0; i < 3; i++)
      d[i] = t[i] * x + b[i] * y + v.n[i] * z;
    g.sample(o, d);
  }
  float total = 0;
  for (int k = 0; k < 8; k++) {
    total += g.sum[k];
    out[(k / 4) * 4 * CELLS + (k & 3)] = pack(std::sqrt(g.sum[k] / RAYS));
  }
  out += 8 * CELLS;
  out[0] = pack(g.open / RAYS);
  out[1] = pack(g.sky / RAYS);
  out[2] = pack(std::sqrt(g.ember / RAYS));
  out[3] = pack(g.wood / std::max(1.e-8f, total));
}
} // namespace

int main(int argc, char **argv) {
  if (!readMesh("pit144.bin", false) || !readMesh("wood149.bin", true)) {
    std::cerr << "Invalid hearth geometry\n";
    return 2;
  }
  order.resize(tris.size());
  std::iota(order.begin(), order.end(), 0);
  build(0, int(order.size()));
  const int count = GROUND + int(verts.size());
  std::cout << tris.size() << " triangles, " << count << " receivers, " << RAYS
            << " rays per receiver\n";
  direct.resize(count);
  std::vector<uint8_t> result(12 * CELLS);
#pragma omp parallel for schedule(dynamic, 64)
  for (int i = 0; i < count; i++)
    direct[i] = reflect(receiver(i));
#pragma omp parallel for schedule(dynamic, 16)
  for (int i = 0; i < count; i++)
    gather(i, &result[i * 4]);
  std::ofstream f(argc > 1 ? argv[1] : "light150.bin", std::ios::binary);
  f.write((char *)result.data(), result.size());
  f.close();
  if (!f) {
    std::cerr << "Could not write light transport\n";
    return 3;
  }
}
