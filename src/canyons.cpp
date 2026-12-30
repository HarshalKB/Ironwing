// Canyons, big valleys, rock arches and caves. Runs after the airbases are placed and keeps clear of them.
// A canyon follows a winding line. The land along it is first raised to a plateau, then the canyon is cut into it.
// A cave is a stretch of canyon with a rock roof: the height map stays the floor and walls, the roof is a mesh of its own.
#include "world.h"
#include "noise.h"

// A jet at 200 m/s turning at 4.5 g needs a radius of about 900 m, at 160 m/s about 580 m.
struct Style { const char* name; float len, bend, w, wall, rise; };
static const Style kGrand = {"GRAND CANYON", 19000, 1150, 175, 0, 560};
static const Style kSnake = {"SERPENT GORGE", 12500, 720, 92, 0, 430};
static const Style kValley = {"GREAT VALLEY", 13000, 2400, 560, 1050, 640};
static const float kStep = 40.f;

static bool wide(const Canyon& c) { return c.w > 130.f; }
// Sine from plain arithmetic: the same to the last bit on Windows and Linux, so both ends of a battle lay the same canyons
static float sinD(float x) {
  x -= floorf(x / (2 * PI) + 0.5f) * (2 * PI);
  if (x > PI * 0.5f) x = PI - x; else if (x < -PI * 0.5f) x = -PI - x;
  float q = x * x;
  return x * (1.f + q * (-1.f / 6 + q * (1.f / 120 + q * (-1.f / 5040 + q * (1.f / 362880)))));
}
static float cosD(float x) { return sinD(x + PI * 0.5f); }
static bool layPath(const World& w, Rng& r, const Style& st, const std::vector<V3>& bases, const std::vector<Canyon>& others, float len, std::vector<V3>& out) {
  out.clear();
  float a = r.range(0, 2 * PI), R = r.range(2000, 15500), hd = r.range(0, 2 * PI);
  V3 p(cosD(a) * R, 0, sinD(a) * R);
  float l1 = st.bend * r.range(2.2f, 3.0f), l2 = st.bend * r.range(1.2f, 1.7f), p1 = r.range(0, 6.28f), p2 = r.range(0, 6.28f);
  float reach = st.w + (st.wall > 0 ? st.wall * 0.75f : 420.f), k = 0;
  int n = (int)(len / kStep), land = 0;
  for (int i = 0; i <= n; i++) {
    float s = i * kStep;
    out.push_back(p);
    if (w.heightAt(p.x, p.z) > 4.f) land++;
    float want = sinD(p1 + s * 2 * PI / (l1 * 2.f)) * 0.85f + sinD(p2 + s * 2 * PI / (l2 * 2.f)) * 0.55f;
    // steer back from the coast and round the airbases
    V3 f(sinD(hd), 0, -cosD(hd)), side(-f.z, 0, f.x);
    float rc = sqrtf(p.x * p.x + p.z * p.z);
    if (rc > 13500.f && dot(f, p) > -0.3f * rc) want = dot(side, p) > 0 ? -1.f : 1.f;
    for (auto& b : bases) {
      V3 to(b.x - p.x, 0, b.z - p.z);
      float d = len2(to) > 1 ? sqrtf(len2(to)) : 1.f;
      if (d < reach + 3300.f) return false;
      if (d < reach + 5200.f && dot(f, to) > 0) want = dot(side, to) > 0 ? -1.f : 1.f;
    }
    if (rc > 18500.f) return false;
    for (auto& c : others) for (size_t j = 0; j < c.p.size(); j += 5) if (dist2d(c.p[j], p) < reach + c.w + (c.wall > 0 ? c.wall * 0.75f : 420.f) + 350.f) return false;
    for (int j = 0, gap = (int)((2.f * reach + 350.f) * 1.7f / kStep); j + gap < i; j += 5) if (dist2d(out[j], p) < 2.f * reach + 350.f) return false;
    k += (clampf(want, -1.f, 1.f) / st.bend - k) * 0.16f;
    hd += k * kStep;
    p += V3(sinD(hd), 0, -cosD(hd)) * kStep;
  }
  return land > n * 0.86f;
}

V3 Canyon::at(float s) const {
  float f = clampf(s / kStep, 0.f, (float)p.size() - 1.001f); int i = (int)f;
  return p[i] + (p[i + 1] - p[i]) * (f - i);
}
V3 Canyon::dir(float s) const { return norm(at(s + 45.f) - at(s - 45.f)); }

// distance d to the centre line (sign: side) and how far along it, for every point near a canyon
static void nearLine(const Canyon& c, float x, float z, int i0, int i1, float& d, float& s) {
  float best = 1e18f; s = 0; float sg = 1;
  for (int i = i0; i < i1; i++) {
    float ax = c.p[i].x, az = c.p[i].z, ex = c.p[i + 1].x - ax, ez = c.p[i + 1].z - az;
    float t = sat(((x - ax) * ex + (z - az) * ez) / (ex * ex + ez * ez));
    float dx = x - ax - ex * t, dz = z - az - ez * t, q = dx * dx + dz * dz;
    if (q < best) { best = q; s = (i + t) * kStep; sg = ex * dz - ez * dx > 0 ? 1.f : -1.f; }
  }
  d = sqrtf(best) * sg;
}
static void nearSpan(const Canyon& c, float x, float z, float extra, int& i0, int& i1) {
  float best = 1e9f; int n = (int)c.p.size();
  for (int i = 0; i < n; i += 2) best = std::min(best, dist2d(c.p[i], V3(x, 0, z)));
  best += extra; i0 = n; i1 = 0;
  for (int i = 0; i < n; i++) if (dist2d(c.p[i], V3(x, 0, z)) <= best) { i0 = std::min(i0, i); i1 = std::max(i1, i); }
  i0 = std::max(0, i0 - 1); i1 = std::min(n - 1, i1 + 1);
}

float Canyon::halfWidth(float s) const { return w * (0.82f + 0.42f * vnoise(s / 620.f, 3.3f, id * 7 + 5)); }
float Canyon::ends(float s, float fade) const { return smooth(0.f, fade, s) * smooth(0.f, fade, length() - s); }

static float cutHeight(const Canyon& c, float x, float z, float d, float s, float top, float floorY, int theme, uint32_t seed) {
  bool valley = c.wall > 0;
  float ad = fabsf(d), W = c.halfWidth(s);
  float e = c.ends(s, 900.f);
  if (e <= 0 || top < floorY + 4.f) return top;
  float depth = top - floorY, wall = valley ? c.wall : clampf(depth * 0.48f, 90.f, 420.f);
  // buttresses and gullies
  float wob = (fbm(x / 260.f, z / 260.f, 4, seed + 61) - 0.5f) * (valley ? 420.f : std::min(W * 0.85f, 120.f));
  float t = (ad + wob * smooth(W * 0.3f, W * 0.9f, ad) - W) / wall, p;
  if (t >= 1.f) return top;
  if (valley) { p = smooth(0.f, 1.f, t); p = p * 0.75f + 0.25f * sat(t); }
  else {                                                   // cliffs with ledges between them
    float n = 3.f, u = sat(t) * n, i = floorf(u);
    p = sat((i + smooth(0.18f, 0.66f, u - i)) / n) * 0.82f + sat(t) * 0.18f;
  }
  float h = floorY + depth * p;
  if (t < 0.05f) h += (fbm(x / 90.f, z / 90.f, 3, seed + 63) * 9.f) * smooth(0.f, W * 0.8f, ad);
  // a river wanders along the bottom (dry in the desert)
  float mid = sinf(s / 210.f) * W * 0.28f, rw = valley ? 55.f : 24.f;
  if (theme != TH_DESERT) h = mixf(-3.5f, h, smooth(rw, rw + 34.f, fabsf(d - mid)));
  for (auto& q : c.spires) {
    float r = sqrtf((x - q.x) * (x - q.x) + (z - q.z) * (z - q.z)) + (vnoise(x / 22.f, z / 22.f, seed + 65) - 0.5f) * 16.f;
    if (r < 60.f) h = std::max(h, floorY + q.y * (1.f - smooth(14.f, 52.f, r)));
  }
  return mixf(top, h, e);
}

void World::carveCanyons(const std::vector<V3>& bases, const std::vector<float>& yaw) {
  canyons.clear(); caves.clear();
  gorge.assign(N * N, 0);
  Rng r(seed * 31 + 7);
  const Style* want[3] = {&kGrand, &kValley, &kSnake};
  for (int k = 0; k < 3; k++) {
    std::vector<V3> best, p; float bs = -1e9f;
    for (float len = want[k]->len; len > 4500.f && best.empty(); len *= 0.8f)
      for (int t = 0; t < 500; t++) {
        if (!layPath(*this, r, *want[k], bases, canyons, len, p)) continue;
        float near = bases.empty() ? 0 : std::min(dist2d(p.front(), bases[0]), dist2d(p.back(), bases[0]));
        float sc = -near - 0.15f * dist2d(p.front(), p.back());
        if (sc > bs) { bs = sc; best = p; }
      }
    if (best.empty()) continue;
    if (!bases.empty() && dist2d(best.back(), bases[0]) < dist2d(best.front(), bases[0])) std::reverse(best.begin(), best.end());
    Canyon c; c.p = best; c.w = want[k]->w; c.wall = want[k]->wall; c.rise = want[k]->rise; c.name = want[k]->name; c.id = k + (int)(seed % 1000) * 3;
    canyons.push_back(c);
  }
  // which stretches get a roof: long caves where the canyon is fairly straight, thin arches anywhere
  for (int ci = 0; ci < (int)canyons.size(); ci++) {
    Canyon& c = canyons[ci];
    if (c.wall > 0) continue;
    float L = c.length(), at = 2300.f; int n = 0;
    while (at < L - 2400.f) {
      Cave v; v.canyon = ci; v.arch = n % 2 == 1;
      v.s0 = at; v.s1 = at + (v.arch ? r.range(70, 130) : wide(c) ? r.range(500, 800) : r.range(600, 1000));
      if (v.s1 > L - 1500.f) break;
      v.high = wide(c) ? r.range(170, 215) : r.range(135, 168);
      v.name = v.arch ? "ARCH" : "CAVE";
      caves.push_back(v);
      at = v.s1 + r.range(1100, 1900); n++;
    }
    if (wide(c)) for (float s = 1600.f; s < L - 1500.f; s += r.range(650, 1250)) {   // towers of rock to weave between
      bool roofed = false; for (auto& v : caves) if (v.canyon == ci && s > v.s0 - 220.f && s < v.s1 + 220.f) roofed = true;
      float side = r.chance(0.5f) ? 1.f : -1.f, off = r.range(0.38f, 0.72f), hi = r.range(130, 290);
      if (roofed) continue;
      V3 f = c.dir(s), q = c.at(s) + V3(-f.z, 0, f.x) * (side * off * c.halfWidth(s)); q.y = hi;
      c.spires.push_back(q);
    }
  }
  // raise the plateaus, then cut
  const float tex = SIZE / N; const int B = 32;
  std::vector<float> raised;
  for (int pass = 0; pass < 2; pass++) {
    if (pass == 1) raised = hf;
    for (auto& c : canyons) {
      bool valley = c.wall > 0;
      float R = pass == 0 ? (valley ? 4700.f : 3700.f) : c.w * 1.3f + (valley ? c.wall + 300.f : 560.f);
      parallelFor(N / B, [&](int a, int b) {
        for (int bj = a; bj < b; bj++) for (int bi = 0; bi < N / B; bi++) {
          float cx = ((bi + 0.5f) * B / N - 0.5f) * SIZE, cz = ((bj + 0.5f) * B / N - 0.5f) * SIZE, half = B * tex * 0.71f;
          int i0, i1; nearSpan(c, cx, cz, 2.f * half + kStep, i0, i1);
          { float d, s; nearLine(c, cx, cz, i0, i1, d, s); if (fabsf(d) > R + half) continue; }
          for (int j = bj * B; j < (bj + 1) * B; j++) for (int i = bi * B; i < (bi + 1) * B; i++) {
            float x = ((i + 0.5f) / N - 0.5f) * SIZE, z = ((j + 0.5f) / N - 0.5f) * SIZE, d, s;
            nearLine(c, x, z, i0, i1, d, s);
            if (fabsf(d) > R) continue;
            float& h = hf[j * N + i];
            if (pass == 1) {
              float was = h; h = cutHeight(c, x, z, d, s, h, 9.f, theme, seed);
              if (was - h > 3.f || fabsf(d) < c.w) gorge[j * N + i] = 255;
              continue;
            }
            float ad = fabsf(d) + (fbm(x / 1500.f, z / 1500.f, 4, seed + 67) - 0.5f) * 1500.f;
            float m = (1.f - smooth(valley ? 2000.f : 1000.f, valley ? 4000.f : 3000.f, ad)) * c.ends(s, 2100.f) * smooth(-30.f, 25.f, h);
            if (m <= 0) continue;
            float P = c.rise * (0.72f + 0.55f * fbm(x / 2600.f, z / 2600.f, 3, seed + 69));
            if (valley) P += 620.f * powf(ridged(x / 2300.f, z / 2300.f, 5, seed + 71), 1.4f);
            else P += 130.f * fbm(x / 700.f, z / 700.f, 4, seed + 73);
            for (size_t k = 0; k < bases.size(); k++) {    // nothing tall near an airbase, least of all in line with the runway
              float dx = x - bases[k].x, dz = z - bases[k].z, q = sqrtf(dx * dx + dz * dz);
              m *= smooth(2400.f, 5200.f, q);
              float along = fabsf(dx * sinf(yaw[k]) + dz * cosf(yaw[k])), across = fabsf(dx * cosf(yaw[k]) - dz * sinf(yaw[k]));
              float lane = 1.f - smooth(600.f + along * 0.12f, 1500.f + along * 0.3f, across);
              P = mixf(P, std::min(P, bases[k].y + std::max(0.f, along - 2200.f) * 0.042f), lane);
            }
            if (P > h) h = mixf(h, P + (h * 0.12f), m);
          }
        }
      });
    }
  }
  // roofs
  auto rawAt = [&](float x, float z) { std::swap(hf, raised); float h = heightAt(x, z); std::swap(hf, raised); return h; };
  std::vector<Cave> keep;
  for (auto& v : caves) {
    const Canyon& c = canyons[v.canyon];
    float L = v.s1 - v.s0;
    v.ns = std::max(8, (int)(L / 11.f)) + 1;
    v.W = c.w * 1.3f + (v.arch ? 260.f : 470.f);
    v.nd = (int)(2 * v.W / 11.f) + 1;
    v.bot.resize(v.ns * v.nd); v.top.resize(v.ns * v.nd);
    float thin = 1e9f;
    for (int i = 0; i < v.ns; i++) {
      float s = v.s0 + L * i / (v.ns - 1);
      V3 f = c.dir(s); v.c.push_back(c.at(s)); v.r.push_back(V3(-f.z, 0, f.x));
      thin = std::min(thin, rawAt(v.c[i].x, v.c[i].z));
      float hw = c.halfWidth(s) * 1.35f;
      for (int j = 0; j < v.nd; j++) {
        float d = -v.W + 2 * v.W * j / (v.nd - 1); V3 q = v.c[i] + v.r[i] * d;
        float u = std::min(fabsf(d) / hw, 1.25f), raw = rawAt(q.x, q.z);
        float n1 = fbm(q.x / 75.f, q.z / 75.f, 3, seed + 81) - 0.5f, n2 = vnoise(q.x / 21.f, q.z / 21.f, seed + 83);
        float bot = 9.f + v.high * (1.f - 0.36f * u * u) + n1 * (wide(c) ? 46.f : 34.f) - 26.f * smooth(0.72f, 0.95f, n2) * (v.arch ? 0.3f : 1.f);
        float edge = smooth(v.W - 60.f, v.W, fabsf(d)), top;
        if (v.arch) top = 9.f + v.high + 38.f + 34.f * smooth(0.2f, 1.1f, u) + n1 * 30.f - 20.f * powf(fabsf(2.f * i / (v.ns - 1) - 1.f), 2.f);
        else top = raw - 25.f * edge;
        top = std::max(top, bot + 14.f);
        v.bot[i * v.nd + j] = bot; v.top[i * v.nd + j] = top;
      }
    }
    if (thin < 9.f + v.high + (v.arch ? 75.f : 65.f)) continue;             // the canyon is too shallow here
    v.x0 = v.z0 = 1e9f; v.x1 = v.z1 = -1e9f;
    for (int i = 0; i < v.ns; i++) for (int k = -1; k <= 1; k += 2) { V3 q = v.c[i] + v.r[i] * (v.W * k); v.x0 = std::min(v.x0, q.x); v.x1 = std::max(v.x1, q.x); v.z0 = std::min(v.z0, q.z); v.z1 = std::max(v.z1, q.z); }
    keep.push_back(v);
  }
  caves = keep;
}

bool World::roofAt(float x, float z, float& bot, float& top, float* inside) const {
  for (auto& v : caves) {
    if (x < v.x0 || x > v.x1 || z < v.z0 || z > v.z1) continue;
    int bi = 0; float bd = 1e18f;
    for (int i = 0; i < v.ns; i++) { float dx = x - v.c[i].x, dz = z - v.c[i].z, q = dx * dx + dz * dz; if (q < bd) { bd = q; bi = i; } }
    if (bd > v.W * v.W) continue;
    const V3& c = v.c[bi]; const V3& r = v.r[bi];
    float sp = (v.s1 - v.s0) / (v.ns - 1), dx = x - c.x, dz = z - c.z;
    float along = (dx * r.z - dz * r.x) / sp, d = dx * r.x + dz * r.z;
    // on the outside of a bend the rows fan out: measure the step between rows at this distance
    int o = along > 0 ? std::min(bi + 1, v.ns - 1) : std::max(bi - 1, 0);
    if (o != bi) { V3 q = v.c[o] + v.r[o] * d, m = c + r * d; float g = fabsf((q.x - m.x) * r.z - (q.z - m.z) * r.x); if (g > 1.f) along *= sp / g; }
    float f = bi + along;
    if (f < 0 || f > v.ns - 1) continue;
    float g = (d / v.W * 0.5f + 0.5f) * (v.nd - 1);
    if (g < 0 || g > v.nd - 1) continue;
    int i = std::min((int)f, v.ns - 2), j = std::min((int)g, v.nd - 2); float a = f - i, b = g - j;
    auto S = [&](const std::vector<float>& t) { const float* q = &t[i * v.nd + j]; return mixf(mixf(q[0], q[1], b), mixf(q[v.nd], q[v.nd + 1], b), a); };
    bot = S(v.bot); top = S(v.top);
    if (inside) *inside = std::min(f, v.ns - 1 - f) * sp;
    return true;
  }
  return false;
}
float World::floorAt(V3 p) const {                         // the surface below p: the top of a cave roof when above it
  float g = groundAt(p.x, p.z), b, t;
  if (roofAt(p.x, p.z, b, t) && p.y > t - 7.f) g = std::max(g, t);
  return g;
}
float World::coverAt(float x, float z) const { float g = groundAt(x, z), b, t; return roofAt(x, z, b, t) ? std::max(g, t) : g; }
bool World::inRoof(V3 p) const { float b, t; return roofAt(p.x, p.z, b, t) && p.y > b && p.y < t - 7.f; }
bool World::solidAt(V3 p) const { float b, t; return p.y < groundAt(p.x, p.z) || (roofAt(p.x, p.z, b, t) && p.y > b && p.y < t); }
float World::darkAt(V3 p) const {
  float b, t, in = 0;
  if (!roofAt(p.x, p.z, b, t, &in) || p.y > b + 4.f) return 0;
  return smooth(-10.f, 130.f, in);
}
bool World::inGorge(float x, float z, float margin) const {
  if (gorge.empty()) return false;
  int m = (int)(margin / (SIZE / N)), ci = (int)((x / SIZE + 0.5f) * N), cj = (int)((z / SIZE + 0.5f) * N), st = std::max(1, m / 2);
  for (int j = cj - m; j <= cj + m; j += st) for (int i = ci - m; i <= ci + m; i += st) if (i >= 0 && j >= 0 && i < N && j < N && gorge[j * N + i]) return true;
  return false;
}

V3 World::clearPoint(const Canyon& c, float s) const {
  V3 p = c.at(s), f = c.dir(s), side(-f.z, 0, f.x); float off = 0;
  for (auto& q : c.spires) {
    V3 v(q.x - p.x, 0, q.z - p.z); float al = fabsf(dot(v, f)), k = dot(v, side);
    if (al < 320.f && fabsf(k) < 200.f) off += (k > 0 ? std::min(0.f, k - 100.f) : std::max(0.f, k + 100.f)) * smooth(320.f, 60.f, al);
  }
  return p + side * off;
}
const Canyon* World::nearestCanyon(V3 p, float& along, float& across) const {
  const Canyon* best = nullptr; across = 1e9f;
  for (auto& c : canyons) { float d, s; nearLine(c, p.x, p.z, 0, (int)c.p.size() - 1, d, s); if (fabsf(d) < fabsf(across)) { across = d; along = s; best = &c; } }
  return best;
}

// ---------------------------------------------------------------- the roofs as meshes
void World::buildRoofs() {
  for (auto& m : roofMesh) m.destroy();
  roofMesh.clear();
  for (auto& v : caves) {
    std::vector<Vtx> vt; std::vector<uint32_t> id;
    auto dark = [&](float in) { return smooth(-10.f, 130.f, in); };
    float sp = (v.s1 - v.s0) / (v.ns - 1);
    auto grid = [&](int nu, int nv, bool flip, const std::function<V3(int, int)>& P, const std::function<float(int, int)>& D) {
      uint32_t o = (uint32_t)vt.size();
      std::vector<V3> n(nu * nv);
      for (int i = 0; i + 1 < nu; i++) for (int j = 0; j + 1 < nv; j++) {
        uint32_t a = i * nv + j, b = a + 1, c = a + nv, d = c + 1;
        V3 x = cross(P(i, j + 1) - P(i, j), P(i + 1, j) - P(i, j)) + cross(P(i + 1, j) - P(i + 1, j + 1), P(i, j + 1) - P(i + 1, j + 1));
        if (flip) x = x * -1.f;
        n[a] += x; n[b] += x; n[c] += x; n[d] += x;
        if (!flip) { uint32_t t[6] = {a, b, c, c, b, d}; for (auto q : t) id.push_back(o + q); }
        else { uint32_t t[6] = {a, c, b, b, c, d}; for (auto q : t) id.push_back(o + q); }
      }
      for (int i = 0; i < nu; i++) for (int j = 0; j < nv; j++) {
        V3 p = P(i, j), m = norm(n[i * nv + j]); Vtx q{};
        q.p[0] = p.x; q.p[1] = p.y; q.p[2] = p.z; q.n[0] = m.x; q.n[1] = m.y; q.n[2] = m.z; q.g = D(i, j); q.e = m.y > 0.5f && q.g <= 0 ? vegetationAt(p.x, p.z, p.y, 1.f - m.y) : 0.f;
        vt.push_back(q);
      }
    };
    auto pt = [&](int i, int j, const std::vector<float>& h) { V3 q = v.c[i] + v.r[i] * (-v.W + 2 * v.W * j / (v.nd - 1)); q.y = h[i * v.nd + j]; return q; };
    // r points right of the direction of travel, so (along, across) runs clockwise seen from above
    grid(v.ns, v.nd, false, [&](int i, int j) { return pt(i, j, v.top); }, [](int, int) { return 0.f; });
    grid(v.ns, v.nd, true, [&](int i, int j) { return pt(i, j, v.bot); }, [&](int i, int) { return dark(std::min(i, v.ns - 1 - i) * sp); });
    for (int e = 0; e < 2; e++) {
      int row = e ? v.ns - 1 : 0; const int K = 10; V3 f = cross(V3(0, 1, 0), v.r[row]) * (e ? -1.f : 1.f);
      if (dot(f, v.c[e ? row - 1 : 1] - v.c[row]) > 0) f = f * -1.f;       // out of the cave
      std::function<V3(int, int)> face = [&](int k, int j) {
        V3 a = pt(row, j, v.bot), b = pt(row, j, v.top), q = a + (b - a) * ((float)k / K);
        return q + f * ((fbm(j * 0.21f, q.y / 38.f, 3, seed + 91 + e) - 0.35f) * 26.f * sinf(PI * k / K));
      };
      int m = v.nd / 2; bool out = dot(cross(face(5, m + 1) - face(5, m), face(6, m) - face(5, m)), f) > 0;   // which way round faces outward
      grid(K + 1, v.nd, !out, face, [](int, int) { return 0.f; });
    }
    Mesh m; m.upload(vt, id); roofMesh.push_back(m);
  }
}
