#include "world.h"
#include "noise.h"
#include <thread>
#include <cstdio>
#include <functional>

World gWorld;

// ---------------------------------------------------------------- noise
float vnoise(float x, float y, uint32_t seed) {
  float fx0 = floorf(x), fy0 = floorf(y);
  int xi = (int)fx0, yi = (int)fy0;
  float fx = x - fx0, fy = y - fy0;
  float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
  float a = hashf(xi, yi, seed), b = hashf(xi + 1, yi, seed), c = hashf(xi, yi + 1, seed), d = hashf(xi + 1, yi + 1, seed);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
float fbm(float x, float y, int oct, uint32_t seed) {
  float s = 0, a = 0.5f, f = 1, nrm = 0;
  for (int i = 0; i < oct; i++) {
    s += a * vnoise(x * f + i * 5.7f, y * f - i * 3.1f, seed + i * 17);
    nrm += a; a *= 0.5f; f *= 2.03f;
  }
  return s / nrm;
}
float ridged(float x, float y, int oct, uint32_t seed) {
  float s = 0, a = 0.5f, f = 1, nrm = 0, w = 1;
  for (int i = 0; i < oct; i++) {
    float n = vnoise(x * f + i * 7.3f, y * f + i * 1.9f, seed + i * 31);
    n = 1.f - fabsf(2.f * n - 1.f);
    n *= n;
    n *= w;
    w = sat(n * 1.6f);
    s += a * n; nrm += a; a *= 0.5f; f *= 2.07f;
  }
  return s / nrm;
}
// tileable value noise
static float tnoise(float x, float y, int period, uint32_t seed) {
  float fx0 = floorf(x), fy0 = floorf(y);
  int xi = (int)fx0, yi = (int)fy0;
  float fx = x - fx0, fy = y - fy0;
  float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
  auto H = [&](int a, int b) { return hashf(((a % period) + period) % period, ((b % period) + period) % period, seed); };
  float a = H(xi, yi), b = H(xi + 1, yi), c = H(xi, yi + 1), d = H(xi + 1, yi + 1);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
static float tfbm(float u, float v, int base, int oct, uint32_t seed) {
  float s = 0, a = 0.5f, nrm = 0;
  int p = base;
  for (int i = 0; i < oct; i++) { s += a * tnoise(u * p, v * p, p, seed + i * 13); nrm += a; a *= 0.5f; p *= 2; }
  return s / nrm;
}

void parallelFor(int n, const std::function<void(int, int)>& fn) {
  int nt = std::max(1, (int)std::thread::hardware_concurrency());
  nt = std::min(nt, 16);
  std::vector<std::thread> th;
  int chunk = (n + nt - 1) / nt;
  for (int t = 0; t < nt; t++) {
    int a = t * chunk, b = std::min(n, a + chunk);
    if (a >= b) break;
    th.emplace_back([=, &fn] { fn(a, b); });
  }
  for (auto& t : th) t.join();
}

// ---------------------------------------------------------------- generation
static float terrainHeight(float x, float z, uint32_t seed, int theme) {
  float px = x * 0.001f, pz = z * 0.001f;
  float wx = fbm(px * 0.17f + 11.3f, pz * 0.17f + 7.1f, 3, seed + 1) * 2 - 1;
  float wz = fbm(px * 0.17f - 5.2f, pz * 0.17f + 19.4f, 3, seed + 2) * 2 - 1;
  float qx = px + wx * 2.8f, qz = pz + wz * 2.8f;
  float cont = fbm(qx * 0.10f, qz * 0.10f, 5, seed + 3);
  float r = sqrtf(px * px + pz * pz) / 24.f;
  float shore = 0.72f - r + (cont - 0.5f) * 0.62f;
  float mm = smooth(0.40f, 0.66f, fbm(qx * 0.06f + 31, qz * 0.06f + 17, 4, seed + 4));
  float rd = ridged(qx * 0.32f, qz * 0.32f, 6, seed + 5);
  float hills = fbm(qx * 0.9f, qz * 0.9f, 5, seed + 6);
  float broad = fbm(qx * 0.22f + 3, qz * 0.22f, 4, seed + 7);
  float mount = mm * powf(rd, 1.45f) * 2000.f * smooth(0.05f, 0.5f, shore);
  float landH = 22.f + broad * 150.f + hills * 65.f;
  if (theme == TH_DESERT) {
    mount *= 0.62f;
    float t = mount / 120.f;
    mount = (floorf(t) + smooth(0.30f, 0.70f, t - floorf(t))) * 120.f;
    float dune = vnoise(px * 2.2f + pz * 0.6f, pz * 5.5f - px * 1.0f, seed + 9);
    landH += dune * 28.f;
  } else if (theme == TH_ARCTIC) {
    mount *= 0.85f;
  }
  // rough country: crags and gullies between the plains and the mountains
  float wild = smooth(0.46f, 0.64f, fbm(qx * 0.13f - 17, qz * 0.13f + 53, 3, seed + 12)) * smooth(0.12f, 0.40f, shore);
  float crag = wild * (1.f - 0.6f * mm) * (powf(ridged(qx * 0.85f, qz * 0.85f, 5, seed + 13), 1.3f) * 520.f + 40.f);
  float land = landH + mount + crag;
  float landFac = smooth(0.0f, 0.22f, shore);
  float h;
  if (shore < 0) h = -(4.f + 260.f * smooth(0.f, 0.35f, -shore));
  else h = land * landFac - (1.f - landFac) * 3.f;
  // inland lakes
  float lk = smooth(0.60f, 0.74f, fbm(px * 0.33f + 90, pz * 0.33f + 40, 3, seed + 11)) * smooth(0.08f, 0.28f, shore) * (1.f - mm);
  h = h * (1.f - lk) + (-9.f) * lk;
  return h;
}

void World::generate(uint32_t sd, int th) {
  seed = sd; theme = th; ready = false;
  canyons.clear(); caves.clear(); gorge.clear();
  hf.assign(N * N, 0.f);
  paint.assign(N * N, 0);
  // the broad shapes on a grid half as fine, smoothly refined (the canyons are cut at full detail later)
  const int M = N / 2;
  std::vector<float> co(M * M);
  parallelFor(M, [&](int a, int b) {
    for (int j = a; j < b; j++)
      for (int i = 0; i < M; i++) co[j * M + i] = terrainHeight(((i + 0.5f) / M - 0.5f) * SIZE, ((j + 0.5f) / M - 0.5f) * SIZE, seed, theme);
  });
  auto C = [&](int i, int j) { return co[std::min(std::max(j, 0), M - 1) * M + std::min(std::max(i, 0), M - 1)]; };
  parallelFor(N, [&](int a, int b) {
    static const float k[2][4] = {{-0.0234375f, 0.2265625f, 0.8671875f, -0.0703125f}, {-0.0703125f, 0.8671875f, 0.2265625f, -0.0234375f}};
    for (int j = a; j < b; j++)
      for (int i = 0; i < N; i++) {                        // four neighbours each way, a quarter cell to either side
        const float *kx = k[i & 1], *ky = k[j & 1]; int bi = (i + 1) / 2 - 2, bj = (j + 1) / 2 - 2; float h = 0;
        for (int y = 0; y < 4; y++) h += ky[y] * (kx[0] * C(bi, bj + y) + kx[1] * C(bi + 1, bj + y) + kx[2] * C(bi + 2, bj + y) + kx[3] * C(bi + 3, bj + y));
        hf[j * N + i] = h;
      }
  });
}

float World::stamp(const Stamp& s) {
  float H = s.h;
  float tex = SIZE / N;
  if (s.autoH) {
    double sum = 0; int c = 0;
    for (int k = 0; k < 16; k++) {
      float a = k * PI / 8;
      sum += heightAt(s.x + cosf(a) * s.r * 0.6f, s.z + sinf(a) * s.r * 0.6f); c++;
    }
    sum += heightAt(s.x, s.z) * 3; c += 3;
    H = std::max((float)(sum / c), 14.f);
  }
  float R = s.r + s.blend;
  int i0 = std::max(0, (int)((s.x - R) / tex + N * 0.5f) - 1), i1 = std::min(N - 1, (int)((s.x + R) / tex + N * 0.5f) + 1);
  int j0 = std::max(0, (int)((s.z - R) / tex + N * 0.5f) - 1), j1 = std::min(N - 1, (int)((s.z + R) / tex + N * 0.5f) + 1);
  for (int j = j0; j <= j1; j++)
    for (int i = i0; i <= i1; i++) {
      float x = ((i + 0.5f) / N - 0.5f) * SIZE, z = ((j + 0.5f) / N - 0.5f) * SIZE;
      float d = sqrtf((x - s.x) * (x - s.x) + (z - s.z) * (z - s.z));
      float w = 1.f - smooth(s.r, R, d);
      if (w > 0) hf[j * N + i] = mixf(hf[j * N + i], H, w);
    }
  return H;
}

void World::paintDisc(float x, float z, float r, float v) {
  float tex = SIZE / N;
  float R = r + tex;
  int i0 = std::max(0, (int)((x - R) / tex + N * 0.5f) - 1), i1 = std::min(N - 1, (int)((x + R) / tex + N * 0.5f) + 1);
  int j0 = std::max(0, (int)((z - R) / tex + N * 0.5f) - 1), j1 = std::min(N - 1, (int)((z + R) / tex + N * 0.5f) + 1);
  uint8_t pv = (uint8_t)(sat(v) * 255);
  for (int j = j0; j <= j1; j++)
    for (int i = i0; i <= i1; i++) {
      float px = ((i + 0.5f) / N - 0.5f) * SIZE, pz = ((j + 0.5f) / N - 0.5f) * SIZE;
      float d = sqrtf((px - x) * (px - x) + (pz - z) * (pz - z));
      if (d <= r) paint[j * N + i] = std::max(paint[j * N + i], pv);
    }
}
void World::paintRoad(V3 a, V3 b, float width, float v, uint32_t sd) {
  float L = dist2d(a, b);
  int segs = std::max(2, (int)(L / 250.f));
  V3 dir = norm(V3(b.x - a.x, 0, b.z - a.z)), perp(-dir.z, 0, dir.x);
  V3 prev = a;
  for (int s = 1; s <= segs; s++) {
    float t = (float)s / segs;
    V3 p = vmix(a, b, t);
    float wig = (hashf(s, (int)sd, 77) - 0.5f) * 220.f * sinf(t * PI);
    p += perp * wig;
    float sl = dist2d(prev, p);
    int steps = std::max(1, (int)(sl / 12.f));
    for (int k = 0; k <= steps; k++) {
      V3 q = vmix(prev, p, (float)k / steps);
      if (inGorge(q.x, q.z, 0)) continue;                 // roads stop at the canyon rim
      paintDisc(q.x, q.z, width * 0.5f, v);
    }
    prev = p;
  }
}

// ---------------------------------------------------------------- queries
float World::heightAt(float x, float z) const {
  float fx = (x / SIZE + 0.5f) * N - 0.5f, fz = (z / SIZE + 0.5f) * N - 0.5f;
  fx = clampf(fx, 0.f, N - 1.001f); fz = clampf(fz, 0.f, N - 1.001f);
  int i = (int)fx, j = (int)fz;
  float tx = fx - i, tz = fz - j;
  const float* p = &hf[j * N + i];
  return mixf(mixf(p[0], p[1], tx), mixf(p[N], p[N + 1], tx), tz);
}
V3 World::normalAt(float x, float z) const {
  float e = SIZE / N;
  float dx = heightAt(x + e, z) - heightAt(x - e, z), dz = heightAt(x, z + e) - heightAt(x, z - e);
  return norm(V3(-dx, 2 * e, -dz));
}
V3 World::floorNormal(V3 p) const {
  float b, t;
  if (!roofAt(p.x, p.z, b, t) || p.y < t - 7.f) return normalAt(p.x, p.z);
  float e = 11.f, dx = coverAt(p.x + e, p.z) - coverAt(p.x - e, p.z), dz = coverAt(p.x, p.z + e) - coverAt(p.x, p.z - e);
  return norm(V3(-dx, 2 * e, -dz));
}
bool World::pavedAt(float x, float z) const {
  int i = (int)((x / SIZE + 0.5f) * N), j = (int)((z / SIZE + 0.5f) * N);
  if (paint.empty() || i < 0 || j < 0 || i >= N || j >= N) return false;
  return paint[j * N + i] > 50;
}
bool World::rayBlocked(V3 a, V3 b, float step) const {
  V3 d = b - a;
  float L = len(d);
  int n = std::max(2, (int)(L / step));
  for (int i = 1; i < n; i++) {
    V3 p = a + d * ((float)i / n);
    if (solidAt(p)) return true;
  }
  return false;
}
float World::flatness(float x, float z, float r) const {
  float h0 = heightAt(x, z), m = 0;
  for (int k = 0; k < 8; k++) {
    float a = k * PI / 4;
    m = std::max(m, fabsf(heightAt(x + cosf(a) * r, z + sinf(a) * r) - h0));
  }
  return m;
}
bool World::findSpot(Rng& rng, V3& out, float minH, float maxH, float flatTol, float flatR, float edgeMargin, const std::vector<V3>& avoid, float avoidDist, int tries) const {
  for (int t = 0; t < tries; t++) {
    float half = SIZE * 0.5f - edgeMargin;
    float x = rng.range(-half, half), z = rng.range(-half, half);
    float h = heightAt(x, z);
    if (h < minH || h > maxH || inGorge(x, z, 260.f)) continue;
    if (flatness(x, z, flatR) > flatTol) continue;
    bool ok = true;
    for (auto& a : avoid) if (dist2d(a, V3(x, 0, z)) < avoidDist) { ok = false; break; }
    if (!ok) continue;
    out = V3(x, h, z);
    return true;
  }
  return false;
}
float World::vegetationAt(float x, float z, float h, float slope) const {
  float px = x * 0.001f, pz = z * 0.001f;
  float moist = fbm(px * 0.45f + 40, pz * 0.45f + 10, 4, seed + 21), patch = fbm(px * 2.2f, pz * 2.2f, 4, seed + 22);
  float veg = (moist * 0.9f + patch * 0.5f - 0.35f) * 1.6f;
  veg *= (1.f - smooth(0.10f, 0.28f, slope)) * smooth(3.f, 14.f, h) * (1.f - smooth(900.f, 1500.f, h));
  return sat(theme == TH_DESERT ? veg * 0.18f : theme == TH_ARCTIC ? veg * 0.55f : veg);
}
float World::cloudDensityAt(float x, float z, float t) const {
  if (cloudCpu.empty()) return 0;
  auto S = [&](float u, float v) {
    u -= floorf(u); v -= floorf(v);
    int i = (int)(u * 1024) & 1023, j = (int)(v * 1024) & 1023;
    return cloudCpu[j * 1024 + i] / 255.f;
  };
  float px = x + t * 6.f, pz = z + t * 2.f;
  return S(px * 0.00004f, pz * 0.00004f) * 0.55f + S(px * 0.00017f + 0.37f, pz * 0.00017f + 0.37f) * 0.30f + S(px * 0.0008f, pz * 0.0008f) * 0.15f;
}

// ---------------------------------------------------------------- bake & upload
void World::finalize(const Atmosphere& a) {
  atmo = a;
  float mn = 1e9f, mx = -1e9f;
  for (float h : hf) { mn = std::min(mn, h); mx = std::max(mx, h); }
  hMin = mn - 5.f; hRange = (mx - mn) + 10.f;
  std::vector<uint16_t> hq(N * N);
  for (int i = 0; i < N * N; i++) hq[i] = (uint16_t)(sat((hf[i] - hMin) / hRange) * 65535.f + 0.5f);

  std::vector<uint8_t> nrm(N * N * 4), pnt(N * N * 2);   // pnt: paint, cave darkness
  V3 sd = norm(atmo.sunDir);
  float sh = sqrtf(sd.x * sd.x + sd.z * sd.z);
  float tanE = sh > 1e-4f ? sd.y / sh : 1e4f;
  V3 sdir2(sh > 1e-4f ? sd.x / sh : 0, 0, sh > 1e-4f ? sd.z / sh : 0);
  bool sunUp = sd.y > 0.03f;
  float tex = SIZE / N;
  // shadows and plants on a grid half as fine
  const int M = N / 2;
  std::vector<float> shd(M * M), plant(M * M);
  parallelFor(M, [&](int a0, int b0) {
    for (int j = a0; j < b0; j++)
      for (int i = 0; i < M; i++) {
        float x = ((i + 0.5f) / M - 0.5f) * SIZE, z = ((j + 0.5f) / M - 0.5f) * SIZE, h = heightAt(x, z);
        float shadow = sunUp ? 1.f : 0.f;
        if (sunUp) {                                       // soft shadow march
          float d = 14.f;
          for (int s = 0; s < 34; s++, d *= 1.21f) {
            float sx = x + sdir2.x * d, sz = z + sdir2.z * d;
            if (fabsf(sx) > SIZE * 0.5f || fabsf(sz) > SIZE * 0.5f) break;
            float hs = heightAt(sx, sz), rayH = h + 2.f + d * tanE;
            float occ = sat((hs - rayH) / (0.05f * d + 6.f) + 0.15f * (hs > rayH ? 1.f : 0.f));
            shadow = std::min(shadow, 1.f - occ);
            if (shadow < 0.02f) break;
          }
        }
        shd[j * M + i] = shadow;
        plant[j * M + i] = vegetationAt(x, z, h, 1.f - normalAt(x, z).y);
      }
  });
  parallelFor(N, [&](int a0, int b0) {
    for (int j = a0; j < b0; j++)
      for (int i = 0; i < N; i++) {
        int il = std::max(i - 1, 0), ir = std::min(i + 1, N - 1), ju = std::max(j - 1, 0), jd = std::min(j + 1, N - 1);
        float h = hf[j * N + i];
        float dx = (hf[j * N + ir] - hf[j * N + il]) / ((ir - il) * tex), dz = (hf[jd * N + i] - hf[ju * N + i]) / ((jd - ju) * tex);
        V3 n = norm(V3(-dx, 1.f, -dz));
        int il2 = std::max(i - 3, 0), ir2 = std::min(i + 3, N - 1), ju2 = std::max(j - 3, 0), jd2 = std::min(j + 3, N - 1);
        float lap = ((hf[j * N + il2] + hf[j * N + ir2] + hf[ju2 * N + i] + hf[jd2 * N + i]) * 0.25f - h) * 0.45f;
        float ao = sat(1.f - lap * 0.06f);
        float x = ((i + 0.5f) / N - 0.5f) * SIZE, z = ((j + 0.5f) / N - 0.5f) * SIZE;
        // the four half-grid cells around this one, weighted 9:3:3:1
        int ci = i / 2, cj = j / 2, ni = std::min(std::max(ci + (i & 1 ? 1 : -1), 0), M - 1), nj = std::min(std::max(cj + (j & 1 ? 1 : -1), 0), M - 1);
        auto S = [&](const std::vector<float>& t) { return (t[cj * M + ci] * 9.f + (t[cj * M + ni] + t[nj * M + ci]) * 3.f + t[nj * M + ni]) * 0.0625f; };
        float shadow = S(shd) * (0.78f + 0.22f * ao), pv = paint[j * N + i] / 255.f, dark = darkAt(V3(x, h, z));
        float veg = S(plant) * (1.f - smooth(0.12f, 0.30f, 1.f - n.y)) * (1.f - smooth(0.05f, 0.3f, pv)) * (1.f - sat(dark * 4.f));
        pnt[(j * N + i) * 2] = paint[j * N + i]; pnt[(j * N + i) * 2 + 1] = (uint8_t)(dark * 255.f);
        uint8_t* o = &nrm[(j * N + i) * 4];
        o[0] = (uint8_t)(sat(n.x * 0.5f + 0.5f) * 255.f + 0.5f);
        o[1] = (uint8_t)(sat(n.z * 0.5f + 0.5f) * 255.f + 0.5f);
        o[2] = (uint8_t)(sat(shadow) * 255.f + 0.5f);
        o[3] = (uint8_t)(sat(veg) * 255.f + 0.5f);
      }
  });

  if (texHeight) glDeleteTextures(1, &texHeight);
  if (texNormal) glDeleteTextures(1, &texNormal);
  if (texPaint) glDeleteTextures(1, &texPaint);
  texHeight = makeTex2D(N, N, GL_R16, GL_RED, GL_UNSIGNED_SHORT, hq.data(), false, false, true);
  texNormal = makeTex2D(N, N, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nrm.data(), true, false, true);
  texPaint = makeTex2D(N, N, GL_RG8, GL_RG, GL_UNSIGNED_BYTE, pnt.data(), true, false, true);
  buildRoofs();
  ready = true;
}

// ---------------------------------------------------------------- GL
static const char* HSAMP = R"GLSL(
uniform sampler2D uHeight;
float sampleH(vec2 xz) {
  return uMisc2.x + textureLod(uHeight, xz / uMisc.w + 0.5, 0.0).r * uMisc2.y;
}
float hash21(vec2 p) { p = fract(p * vec2(443.897, 441.423)); p += dot(p, p + 19.19); return fract(p.x * p.y); }
)GLSL";

static const char* TERRAIN_VS = R"GLSL(
layout(location=0) in vec2 aIJ;
uniform vec2 uOrigin; uniform float uS; uniform vec2 uCenter; uniform float uHalf; uniform int uWater;
out vec3 vW;
void main() {
  vec2 xz = uOrigin + aIJ * uS;
  float h = 0.0;
  if (uWater == 0) {
    h = sampleH(xz);
    vec2 od = mod(aIJ, 2.0);
    if (od.x + od.y > 0.5) {
      float m = smoothstep(0.70, 0.94, max(abs(xz.x - uCenter.x), abs(xz.y - uCenter.y)) / uHalf);
      if (m > 0.0) {
        float hc;
        if (od.x > 0.5 && od.y < 0.5) hc = 0.5 * (sampleH(xz - vec2(uS, 0.0)) + sampleH(xz + vec2(uS, 0.0)));
        else if (od.y > 0.5 && od.x < 0.5) hc = 0.5 * (sampleH(xz - vec2(0.0, uS)) + sampleH(xz + vec2(0.0, uS)));
        else hc = 0.5 * (sampleH(xz + vec2(-uS, uS)) + sampleH(xz + vec2(uS, -uS)));
        h = mix(h, hc, m);
      }
    }
  }
  vW = vec3(xz.x, h, xz.y);
  gl_Position = uVP * vec4(vW - uCam.xyz, 1.0);
}
)GLSL";

static const char* ROOF_VS = R"GLSL(
layout(location=0) in vec3 aP; layout(location=1) in vec3 aN; layout(location=3) in vec2 aGE;
out vec3 vW; out vec3 vRN; out float vDark; out float vVeg;
void main() { vW = aP; vRN = aN; vDark = aGE.x; vVeg = aGE.y; gl_Position = uVP * vec4(aP - uCam.xyz, 1.0); }
)GLSL";
static const char* TERRAIN_FS = R"GLSL(
float hash2(vec2 p) { p = fract(p * vec2(0.1031, 0.1030) + 0.137); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }
in vec3 vW;
uniform sampler2D uNrm; uniform sampler2D uPaint; uniform sampler2D uDetail;
#ifdef ROOF
in vec3 vRN; in float vDark; in float vVeg;
#endif
out vec4 oc;
void main() {
  vec3 rel = vW - uCam.xyz;
  float dist = length(rel);
  vec3 dir = rel / dist;
  vec2 uv = vW.xz / uMisc.w + 0.5;
  vec4 nt = texture(uNrm, uv);
  vec3 n; n.xz = nt.rg * 2.0 - 1.0; n.y = sqrt(max(1.0 - dot(n.xz, n.xz), 0.0));
  float shadow = nt.b, veg = nt.a;
  vec2 pt = texture(uPaint, uv).rg;
  float dark = pt.g;
#ifdef ROOF
  n = normalize(vRN); shadow = 1.0; veg = vVeg; pt.r = 0.0; dark = vDark;
#endif
  vec3 gn = n;                                             // before the fine bumps
  float h = vW.y;
  float th = uMisc.x;
  vec3 sand = th > 0.5 && th < 1.5 ? vec3(0.62, 0.47, 0.29) : vec3(0.56, 0.50, 0.36);
  float bd = th > 0.5 && th < 1.5 ? 1.0 : 0.0, ba = th > 1.5 ? 1.0 : 0.0;   // desert, arctic
  vec3 col;
#ifndef ROOF
  if (h < -1.5) {
    col = mix(sand * 0.8, vec3(0.03, 0.08, 0.09), smoothstep(0.0, 22.0, -h));
    float ndl = max(dot(n, uSunDir.xyz), 0.0);
    col *= uSunCol.rgb * ndl * shadow * 0.5 + uSkyHor.rgb * 0.5;
  } else
#endif
  {
    float f2 = 1.0 - smoothstep(400.0, 2600.0, dist);
    float f3 = 1.0 - smoothstep(120.0, 700.0, dist);
    mat2 rot = mat2(0.8, -0.6, 0.6, 0.8);
    vec2 wp = vW.xz;
    float dn1 = texture(uDetail, wp * 0.0105).r * 0.55 + texture(uDetail, rot * wp * (25.0 / 6000.0) + 0.2).r * 0.45;
    float dn2 = texture(uDetail, wp * (19.0 / 6000.0) + 0.3).g * 0.6 + texture(uDetail, rot * wp * (10.0 / 6000.0)).g * 0.4;
    vec4 d2 = mix(vec4(0.5), 0.5 * (texture(uDetail, wp * 0.083) + texture(uDetail, rot * wp * (310.0 / 6000.0) + 0.37)), f2);
    vec4 d3 = mix(vec4(0.5), 0.5 * (texture(uDetail, wp * 0.55) + texture(uDetail, rot * wp * 0.31 + 0.11)), f3);
    // cliffs: the detail runs along the face, not down from above, with cracks and layers of rock
    float cliff = smoothstep(0.22, 0.50, 1.0 - gn.y);
    vec2 cp = vec2(abs(gn.x) > abs(gn.z) ? vW.z : vW.x, h);
    vec3 tang = normalize(vec3(-gn.z, 0.0, gn.x) + vec3(1e-4, 0.0, 0.0));
    vec4 c1 = texture(uDetail, cp * vec2(0.0070, 0.0024)), c2 = texture(uDetail, cp * vec2(0.034, 0.011) + 0.3), c3 = texture(uDetail, cp * vec2(0.16, 0.075) + 0.7);
    vec2 bump = (d2.rg - 0.5) * 0.32 * f2 + (d3.ba - 0.5) * 0.30 * f3;
    n.xz += bump * (1.0 - cliff);
    n += cliff * (tang * ((c1.r - 0.5) * 0.9 + (c2.g - 0.5) * 0.9 * f2 + (c3.r - 0.5) * 0.7 * f3) + vec3(0.0, 1.0, 0.0) * ((c2.r - 0.5) * 0.7 * f2 + (c3.g - 0.5) * 0.6 * f3));
    n = normalize(n);
    float slope = 1.0 - mix(n.y, gn.y, 0.7);
    float p = pt.r;
    vec3 gA = vec3(0.048, 0.092, 0.026), gB = vec3(0.115, 0.115, 0.048), forest = vec3(0.020, 0.042, 0.018);   // temperate
    vec3 rock = vec3(0.26, 0.245, 0.22), snow = vec3(0.86, 0.9, 0.95);
    float snowLine = 1350.0;
    if (bd > 0.5) {     // desert
      gA = vec3(0.50, 0.37, 0.21); gB = vec3(0.62, 0.47, 0.27); forest = vec3(0.26, 0.25, 0.10);
      rock = vec3(0.36, 0.22, 0.14); snow = vec3(0.8, 0.78, 0.74); snowLine = 99999.0;
    } else if (ba > 0.5) {     // arctic
      gA = vec3(0.60, 0.65, 0.70); gB = vec3(0.78, 0.82, 0.88); forest = vec3(0.07, 0.11, 0.09);
      rock = vec3(0.22, 0.22, 0.24); snow = vec3(0.90, 0.93, 0.97); snowLine = 120.0;
    }
    vec3 ground = mix(gA, gB, smoothstep(0.30, 0.80, dn1 * 0.75 + dn2 * 0.25 + (d2.r - 0.5) * 0.25 * f2));
    ground *= 0.86 + 0.28 * mix(0.5, d3.g, f3);
    float vg = veg + (dn1 - 0.5) * 0.35 + (d2.g - 0.5) * 0.30 * f2 + (d3.r - 0.5) * 0.25 * f3;
    ground = mix(ground, forest * (0.8 + 0.4 * d2.g), smoothstep(0.30, 0.62, vg));
    float strata = 0.74 + 0.5 * texture(uDetail, vec2((vW.x + vW.z) * (22.0 / 6000.0), h * 0.041)).g;
    // layers of different rock, gently tilted and wavy
    float ly = h + (dn1 - 0.5) * 26.0 + 14.0 * sin(vW.x * 0.0011 + vW.z * 0.0007);
    float b1 = texture(uDetail, vec2(0.37, ly * 0.00175)).r, b2 = texture(uDetail, vec2(0.71, ly * 0.0092)).g;
    vec3 warm = bd > 0.5 ? vec3(0.56, 0.25, 0.12) : (ba > 0.5 ? vec3(0.17, 0.20, 0.26) : vec3(0.36, 0.25, 0.17));
    vec3 pale = bd > 0.5 ? vec3(0.66, 0.50, 0.34) : (ba > 0.5 ? vec3(0.36, 0.38, 0.42) : vec3(0.42, 0.38, 0.31));
    vec3 lay = mix(rock, warm, smoothstep(0.42, 0.62, b1));
    lay = mix(lay, pale, smoothstep(0.52, 0.68, b2) * (bd > 0.5 ? 0.6 : 0.40));
    lay *= 1.0 - 0.25 * smoothstep(0.60, 0.40, b2);
    vec3 rk = lay * mix(strata, 0.62 + 0.76 * c1.g, cliff) * (0.8 + 0.4 * dn2) * mix(1.0, 0.65 + 0.7 * c2.r, cliff * f2);
    float rockAmt = smoothstep(0.20, 0.42, slope + (dn2 - 0.5) * 0.18);
    vec3 alb = mix(ground, rk, rockAmt);
    float sandAmt = 1.0 - smoothstep(1.0, 8.0, h + (dn1 - 0.5) * 6.0);
    alb = mix(alb, sand, sandAmt * (1.0 - rockAmt * 0.8));
    float sl = snowLine + (dn2 - 0.5) * 260.0;
    float snowAmt = smoothstep(sl, sl + 200.0, h) * (1.0 - smoothstep(0.45, 0.75, slope));
    alb = mix(alb, snow, snowAmt);
    float baseAmt = smoothstep(0.62, 0.95, p);
    float roadAmt = smoothstep(0.18, 0.40, p) * (1.0 - baseAmt);
    vec3 dirt = mix(vec3(0.28, 0.23, 0.15), vec3(0.45, 0.34, 0.22), bd);
    alb = mix(alb, dirt * (0.85 + 0.3 * d3.g), roadAmt * 0.9);
    alb = mix(alb, vec3(0.30, 0.30, 0.29) * (0.85 + 0.3 * d2.g), baseAmt);
    float ndl = max(dot(n, uSunDir.xyz), 0.0);
    vec3 direct = uSunCol.rgb * ndl * shadow;
    vec3 amb = mix(uSkyHor.rgb * 0.40, uSkyTop.rgb * 0.70, n.y * 0.5 + 0.5) * (0.45 + 0.55 * shadow);
#ifdef ROOF
    direct *= 1.0 - smoothstep(0.0, 0.3, dark);
#endif
    col = alb * (direct + amb) * (1.0 - 0.86 * dark);
    // deep in a cave: the aircraft's own lights, brightest straight ahead
    float beam = pow(max(dot(dir, uCamF.xyz), 0.0), 3.0) * exp(-dist * 0.0042) + 0.5 * exp(-dist * 0.03);
    col += alb * dark * beam * vec3(1.15, 1.2, 1.3) * (0.35 + 0.65 * max(dot(n, -dir), 0.0));
    // cheap specular on snow / wet
    vec3 hv = normalize(uSunDir.xyz - dir);
    col += uSunCol.rgb * pow(max(dot(n, hv), 0.0), 40.0) * snowAmt * 0.15 * shadow;
  }
  if (uMisc2.w > 0.5) {
    int m = int(uMisc2.w + 0.5);
    if (m == 1) col = vec3(shadow); else if (m == 2) col = vec3(veg); else if (m == 3) col = vec3(n.y); else if (m == 4) col = vec3(nt.rg, 0.0);
  } else
  col = applyFog(col, dist, dir, h);
  oc = vec4(col, 1.0);
}
)GLSL";

static const char* WATER_FS = R"GLSL(
in vec3 vW;
uniform sampler2D uDetail;
out vec4 oc;
vec2 wave(vec2 p, vec2 d, float lambda, float amp, float t, float dist) {
  amp *= 1.0 - smoothstep(lambda * 40.0, lambda * 160.0, dist);
  d = round(d / lambda * 6000.0) / 6000.0;   // whole cycles in 6 km
  float k = 6.2831853 * length(d); d = normalize(d);
  float ph = dot(p, d) * k + t * sqrt(9.8 * k);
  return d * (amp * k * cos(ph));
}
void main() {
  vec3 rel = vW - uCam.xyz;
  float dist = length(rel);
  vec3 dir = rel / dist;
  float seabed = sampleH(vW.xz);
  float depth = -seabed;
  if (depth < -0.3) discard;
  float t = uCam.w;
  float fade = 1.0 - smoothstep(600.0, 6000.0, dist);
  vec2 s = wave(vW.xz, normalize(vec2(1.0, 0.4)), 23.0, 0.55, t, dist) + wave(vW.xz, normalize(vec2(0.3, 1.0)), 11.0, 0.30, t * 1.1, dist)
         + wave(vW.xz, normalize(vec2(-0.7, 0.6)), 5.3, 0.16, t * 0.9, dist) + wave(vW.xz, normalize(vec2(0.9, -0.3)), 2.6, 0.08, t * 1.3, dist);
  vec2 dt = texture(uDetail, vW.xz * 0.05 + t * 0.01).ba - 0.5;
  s += dt * 0.35 * (1.0 - smoothstep(0.0, 700.0, dist));
  vec3 N = normalize(vec3(-s.x * fade * 0.6, 1.0, -s.y * fade * 0.6));
  float cosv = clamp(dot(N, -dir), 0.0, 1.0);
  float fres = 0.02 + 0.98 * pow(1.0 - cosv, 5.0);
  vec3 R = reflect(dir, N);
  R.y = abs(R.y);
  vec3 refl = skyBase(R);
  float sp = pow(max(dot(R, uSunDir.xyz), 0.0), 700.0) * 4.0 + pow(max(dot(R, uSunDir.xyz), 0.0), 60.0) * 0.12;
  refl += uSunCol.rgb * sp;
  float th = uMisc.x;
  vec3 deepC = th > 1.5 ? vec3(0.02, 0.07, 0.10) : vec3(0.015, 0.06, 0.09);
  vec3 shalC = th > 0.5 && th < 1.5 ? vec3(0.10, 0.42, 0.40) : vec3(0.08, 0.36, 0.34);
  float ab = 1.0 - exp(-max(depth, 0.0) * 0.07);
  vec3 body = mix(shalC, deepC, ab);
  float lum = 0.35 + 0.65 * clamp(uSunDir.y, 0.0, 1.0);
  body *= (uSunCol.rgb * 0.18 * lum + uSkyHor.rgb * 0.55);
  vec3 col = mix(body, refl, fres);
  // foam
  float fn = texture(uDetail, vW.xz * 0.09 + vec2(t * 0.02, 0.0)).r;
  float foam = smoothstep(2.6, 0.2, depth) * smoothstep(0.35, 0.8, fn + 0.25 * sin(t * 1.5 + depth * 3.0));
  foam += smoothstep(0.78, 0.95, fn) * 0.12 * fade;
  col = mix(col, vec3(0.9, 0.95, 1.0) * (0.35 + 0.65 * clamp(uSunDir.y + 0.2, 0.0, 1.0)) , clamp(foam, 0.0, 0.85));
  float alpha = clamp(1.0 - exp(-max(depth, 0.0) * 0.45), 0.0, 1.0);
  alpha = clamp(max(alpha, fres) * 0.97 + foam * 0.5, 0.0, 1.0);
  alpha *= smoothstep(-0.3, 0.4, depth);
  col = applyFog(col, dist, dir, 0.0);
  oc = vec4(col, alpha);
}
)GLSL";

static const char* SKY_VS = R"GLSL(
out vec2 vNdc;
void main() {
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  vNdc = p * 2.0 - 1.0;
  gl_Position = vec4(vNdc, 0.0, 1.0);
}
)GLSL";
static const char* SKY_FS = R"GLSL(
in vec2 vNdc; out vec4 oc;
float hash21(vec2 p) { p = fract(p * vec2(443.897, 441.423)); p += dot(p, p + 19.19); return fract(p.x * p.y); }
void main() {
  vec3 d = normalize(uCamF.xyz + vNdc.x * uCamR.xyz + vNdc.y * uCamU.xyz);
  vec3 c = skyBase(d);
  float s = dot(d, uSunDir.xyz);
  c += uSunCol.rgb * smoothstep(0.99965, 0.99990, s) * 9.0;
  if (uMisc.y > 0.02 && d.y > 0.0) {
    vec2 g = d.xz / (d.y + 0.25) * 90.0;
    float r = hash21(floor(g));
    float st = step(0.987, r) * smoothstep(0.3, 0.0, length(fract(g) - 0.5) - 0.12);
    c += vec3(0.8, 0.85, 1.0) * st * uMisc.y * 1.5 * smoothstep(0.0, 0.2, d.y);
  }
  oc = vec4(c, 1.0);
}
)GLSL";

static const char* CLOUD_VS = R"GLSL(
out vec3 vW;
void main() {
  vec2 p = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1)) * 2.0 - 1.0;
  vW = vec3(uCam.x + p.x * 70000.0, uFog.z, uCam.z + p.y * 70000.0);
  gl_Position = uVP * vec4(vW - uCam.xyz, 1.0);
}
)GLSL";
static const char* CLOUD_FS = R"GLSL(
in vec3 vW; out vec4 oc;
uniform sampler2D uCloud; uniform int uQ;
void main() {
  vec3 rel = vW - uCam.xyz;
  float dist = length(rel);
  vec3 dir = rel / dist;
  float above = step(uFog.z, uCam.y);
  vec2 p = vW.xz + vec2(uCam.w * 6.0, uCam.w * 2.0);
  float n1 = texture(uCloud, p * 0.00004).r;
  float n2 = texture(uCloud, p * 0.00017 + 0.37).r;
  float dens = n1 * 0.55 + n2 * 0.30;
  if (uQ > 1) dens += texture(uCloud, p * 0.0008).r * 0.15; else dens += 0.075;
  float thr = 1.0 - uFog.w;
  float d = smoothstep(thr, thr + 0.20, dens);
  if (d < 0.01) discard;
  float lt = 0.0;
  if (uQ > 0) {
    vec2 sp = p + normalize(uSunDir.xz + 0.0001) * 700.0;
    float ds = texture(uCloud, sp * 0.00004).r * 0.55 + texture(uCloud, sp * 0.00017 + 0.37).r * 0.30 + 0.075;
    lt = clamp((dens - ds) * 4.0 + 0.5, 0.0, 1.0);
  } else lt = 0.5;
  float sunUp = clamp(uSunDir.y * 2.0 + 0.2, 0.0, 1.0);
  vec3 ambc = mix(uSkyHor.rgb, uSkyTop.rgb, 0.4) * 0.9;
  vec3 top = uSunCol.rgb * (0.30 + 0.30 * (1.0 - lt) * sunUp) * 0.9 + ambc * 0.75;
  vec3 bot = ambc * mix(0.95, 0.60, d) + uSunCol.rgb * 0.05 * (1.0 - d) * sunUp;
  vec3 col = mix(bot, top, above) * (0.85 + 0.25 * (1.0 - d));
  float fade = (1.0 - smoothstep(26000.0, 60000.0, dist)) * smoothstep(25.0, 160.0, abs(uCam.y - uFog.z));
  col = applyFog(col, dist, dir, uFog.z);
  oc = vec4(col, d * fade * 0.96);
}
)GLSL";

static const char* TREE_VS = R"GLSL(
layout(location=0) in vec3 aP; layout(location=1) in vec3 aN; layout(location=2) in vec3 aC;
uniform vec2 uSnap; uniform int uGrid; uniform float uSp;
uniform sampler2D uNrm; uniform sampler2D uPaint;
out vec3 vCol; out vec3 vN; out vec3 vW; out float vSh;
void main() {
  int id = gl_InstanceID;
  int gx = id % uGrid, gz = id / uGrid;
  vec2 cell = uSnap + vec2(float(gx - uGrid / 2), float(gz - uGrid / 2));
  float h1 = hash21(cell), h2 = hash21(cell + 17.3), h3 = hash21(cell + 41.7), h4 = hash21(cell + 5.9);
  vec2 xz = (cell + vec2(h1, h2)) * uSp;
  vec2 rel = xz - uCam.xz;
  float d = length(rel);
  float R = float(uGrid) * 0.5 * uSp;
  vec2 uv = xz / uMisc.w + 0.5;
  vec4 nt = textureLod(uNrm, uv, 0.0);
  vec2 nxz = nt.rg * 2.0 - 1.0;
  float ny = sqrt(max(1.0 - dot(nxz, nxz), 0.0));
  float pv = textureLod(uPaint, uv, 0.0).r;
  float h = sampleH(xz);
  float dens = smoothstep(0.40, 0.80, nt.a);
  bool valid = d < R * 0.96 && dot(rel, uCamF.xz) > -uSp * 3.0 && h3 < dens && h > 3.0 && ny > 0.86 && pv < 0.12;
  if (!valid) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vCol = vec3(0.0); vN = vec3(0.0, 1.0, 0.0); vW = vec3(0.0); vSh = 1.0; return; }
  float sc = (0.65 + 0.8 * h4) * (1.0 - smoothstep(R * 0.55, R * 0.95, d));
  float yaw = h1 * 6.2831;
  float cs = cos(yaw), sn = sin(yaw);
  vec3 lp = aP * sc;
  vec3 wp = vec3(xz.x + lp.x * cs - lp.z * sn, h + lp.y - 0.3, xz.y + lp.x * sn + lp.z * cs);
  vN = vec3(aN.x * cs - aN.z * sn, aN.y, aN.x * sn + aN.z * cs);
  float th = uMisc.x;
  vec3 c = aC;
  if (aC.g > aC.r * 1.2) {   // foliage
    c *= 0.75 + 0.5 * h2;
    if (th > 0.5 && th < 1.5) c = c * vec3(1.9, 1.5, 0.9);
    else if (th > 1.5) c = mix(c, vec3(0.75, 0.8, 0.85), 0.35 + 0.25 * aP.y / 10.0);
  }
  vCol = c; vW = wp; vSh = nt.b;
  gl_Position = uVP * vec4(wp - uCam.xyz, 1.0);
}
)GLSL";
static const char* TREE_FS = R"GLSL(
in vec3 vCol; in vec3 vN; in vec3 vW; in float vSh; out vec4 oc;
void main() {
  vec3 rel = vW - uCam.xyz; float dist = length(rel); vec3 dir = rel / dist;
  vec3 n = normalize(vN);
  float ndl = max(dot(n, uSunDir.xyz), 0.0) * 0.8 + 0.2 * max(dot(n, uSunDir.xyz) + 0.5, 0.0);
  vec3 amb = mix(uSkyHor.rgb * 0.4, uSkyTop.rgb * 0.7, n.y * 0.5 + 0.5) * (0.5 + 0.5 * vSh);
  vec3 col = vCol * 0.75 * (uSunCol.rgb * ndl * vSh + amb);
  col = applyFog(col, dist, dir, vW.y);
  oc = vec4(col, 1.0);
}
)GLSL";

static void buildTreeMesh(Mesh& m) {
  std::vector<Vtx> v; std::vector<uint32_t> idx;
  auto addV = [&](V3 p, V3 n, V3 c) { Vtx x; x.p[0] = p.x; x.p[1] = p.y; x.p[2] = p.z; x.n[0] = n.x; x.n[1] = n.y; x.n[2] = n.z; x.c[0] = c.x; x.c[1] = c.y; x.c[2] = c.z; x.g = 0; x.e = 0; v.push_back(x); return (uint32_t)v.size() - 1; };
  auto cone = [&](V3 base, float r, float h, int sides, V3 col, float rot) {
    uint32_t apex = 0;
    std::vector<uint32_t> ring;
    for (int i = 0; i < sides; i++) {
      float a0 = rot + 2 * PI * i / sides, a1 = rot + 2 * PI * (i + 1) / sides, am = (a0 + a1) * 0.5f;
      V3 nrm = norm(V3(cosf(am) * h, r * 0.8f, sinf(am) * h));
      uint32_t p0 = addV(base + V3(cosf(a0) * r, 0, sinf(a0) * r), nrm, col * 0.7f);
      uint32_t p1 = addV(base + V3(cosf(a1) * r, 0, sinf(a1) * r), nrm, col * 0.7f);
      apex = addV(base + V3(0, h, 0), nrm, col * 1.15f);
      idx.push_back(p0); idx.push_back(apex); idx.push_back(p1);
    }
  };
  auto trunk = [&](V3 base, float r, float h, V3 col) {
    for (int i = 0; i < 3; i++) {
      float a0 = 2 * PI * i / 3, a1 = 2 * PI * (i + 1) / 3, am = (a0 + a1) * 0.5f;
      V3 nrm(cosf(am), 0, sinf(am));
      uint32_t p0 = addV(base + V3(cosf(a0) * r, 0, sinf(a0) * r), nrm, col), p1 = addV(base + V3(cosf(a1) * r, 0, sinf(a1) * r), nrm, col);
      uint32_t p2 = addV(base + V3(cosf(a0) * r, h, sinf(a0) * r), nrm, col), p3 = addV(base + V3(cosf(a1) * r, h, sinf(a1) * r), nrm, col);
      idx.push_back(p0); idx.push_back(p2); idx.push_back(p1); idx.push_back(p1); idx.push_back(p2); idx.push_back(p3);
    }
  };
  V3 offs[3] = {V3(0, 0, 0), V3(5.5f, 0, 2.5f), V3(-3.5f, 0, 5.f)};
  float sz[3] = {1.0f, 0.8f, 0.9f};
  for (int t = 0; t < 3; t++) {
    float s = sz[t];
    trunk(offs[t], 0.35f * s, 2.5f * s, V3(0.22f, 0.15f, 0.08f));
    cone(offs[t] + V3(0, 1.4f * s, 0), 2.6f * s, 6.5f * s, 5, V3(0.10f, 0.26f, 0.07f), 0.3f * t);
    cone(offs[t] + V3(0, 4.4f * s, 0), 1.8f * s, 5.2f * s, 5, V3(0.12f, 0.29f, 0.08f), 0.9f + 0.3f * t);
  }
  m.upload(v, idx);
}

void World::initGL(int quality) {
  makeShader(shTerrain, "terrain", (std::string(HSAMP) + TERRAIN_VS).c_str(), (std::string(HSAMP) + TERRAIN_FS).c_str());
  makeShader(shRoof, "roof", ROOF_VS, ("#define ROOF\n" + std::string(HSAMP) + TERRAIN_FS).c_str());
  makeShader(shWater, "water", (std::string(HSAMP) + TERRAIN_VS).c_str(), (std::string(HSAMP) + WATER_FS).c_str());
  makeShader(shSky, "sky", SKY_VS, SKY_FS);
  makeShader(shCloud, "cloud", CLOUD_VS, CLOUD_FS);
  makeShader(shTree, "tree", (std::string(HSAMP) + TREE_VS).c_str(), TREE_FS);
  buildTreeMesh(treeMesh);
  // detail + cloud textures
  {
    const int S = 512;
    std::vector<uint8_t> d(S * S * 4);
    parallelFor(S, [&](int a, int b) {
      for (int j = a; j < b; j++)
        for (int i = 0; i < S; i++) {
          float u = (i + 0.5f) / S, v = (j + 0.5f) / S;
          uint8_t* o = &d[(j * S + i) * 4];
          o[0] = (uint8_t)(sat((tfbm(u, v, 4, 5, 3) - 0.5f) * 1.7f + 0.5f) * 255);
          o[1] = (uint8_t)(sat((tfbm(u, v, 4, 4, 9) - 0.5f) * 1.6f + 0.5f) * 255);
          o[2] = (uint8_t)(sat(tfbm(u, v, 16, 2, 5)) * 255);
          o[3] = (uint8_t)(sat(tfbm(u, v, 8, 3, 7)) * 255);
        }
    });
    texDetail = makeTex2D(S, S, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, d.data(), true, true, true);
    const int C = 1024;
    cloudCpu.resize(C * C);
    parallelFor(C, [&](int a, int b) {
      for (int j = a; j < b; j++)
        for (int i = 0; i < C; i++) {
          float u = (i + 0.5f) / C, v = (j + 0.5f) / C;
          float n = tfbm(u, v, 4, 7, 21);
          cloudCpu[j * C + i] = (uint8_t)(sat((n - 0.28f) * 1.9f) * 255);
        }
    });
    texCloud = makeTex2D(C, C, GL_R8, GL_RED, GL_UNSIGNED_BYTE, cloudCpu.data(), true, true, true);
  }
  glInited = true;
  setQuality(quality);
}

void World::setQuality(int q) {
  // 0 low, 1 medium, 2 high, 3 ultra
  static const int rn[4] = {96, 128, 128, 160};
  static const float rs[4] = {18.f, 14.f, 11.f, 9.f};
  static const int tg[4] = {0, 52, 72, 92};
  static const float tsp[4] = {40.f, 40.f, 6000.f / 176.f, 30.f};   // whole trees per 6 km
  ringN = rn[q]; ringS0 = rs[q];
  ringLevels = (int)ceilf(log2f(100000.f / (ringN * ringS0))) + 1;
  treeGrid = tg[q]; treeSpacing = tsp[q];
  cloudQuality = q >= 2 ? 2 : (q >= 1 ? 1 : 0);
  if (!glInited) return;
  if (ringVao) { glDeleteVertexArrays(1, &ringVao); glDeleteBuffers(1, &ringVbo); glDeleteBuffers(1, &ringEbo); }
  int N1 = ringN + 1;
  std::vector<float> vt(N1 * N1 * 2);
  for (int j = 0; j < N1; j++) for (int i = 0; i < N1; i++) { vt[(j * N1 + i) * 2] = (float)i; vt[(j * N1 + i) * 2 + 1] = (float)j; }
  std::vector<uint32_t> id;
  id.reserve(ringN * ringN * 6);
  for (int r = 0; r < ringN; r++)
    for (int c = 0; c < ringN; c++) {
      uint32_t i00 = r * N1 + c, i01 = (r + 1) * N1 + c, i10 = r * N1 + c + 1, i11 = (r + 1) * N1 + c + 1;
      id.push_back(i00); id.push_back(i01); id.push_back(i10);
      id.push_back(i10); id.push_back(i01); id.push_back(i11);
    }
  glGenVertexArrays(1, &ringVao);
  glGenBuffers(1, &ringVbo);
  glGenBuffers(1, &ringEbo);
  glBindVertexArray(ringVao);
  glBindBuffer(GL_ARRAY_BUFFER, ringVbo);
  glBufferData(GL_ARRAY_BUFFER, vt.size() * 4, vt.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ringEbo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, id.size() * 4, id.data(), GL_STATIC_DRAW);
  glBindVertexArray(0);
}

void World::bindTextures() {
  glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texHeight);
  glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, texNormal);
  glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, texPaint);
  glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, texDetail);
  glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, texCloud);
}

void World::drawRings(Shader& sh, bool water) {
  sh.use();
  sh.i1("uHeight", 0); sh.i1("uNrm", 1); sh.i1("uPaint", 2); sh.i1("uDetail", 3);
  sh.i1("uWater", water ? 1 : 0);
  glBindVertexArray(ringVao);
  float camx = gEnv.cam[0], camz = gEnv.cam[2];
  float pcx = 0, pcz = 0, phalf = 0;
  std::vector<GLsizei> counts;
  std::vector<const void*> offs;
  int N = ringN;
  for (int l = 0; l < ringLevels; l++) {
    float s = ringS0 * (float)(1 << l);
    float cx = floorf(camx / (2 * s)) * 2 * s, cz = floorf(camz / (2 * s)) * 2 * s;
    float half = N * s * 0.5f;
    float ox = cx - half, oz = cz - half;
    sh.f2("uOrigin", ox, oz);
    sh.f1("uS", s);
    sh.f2("uCenter", cx, cz);
    sh.f1("uHalf", half);
    counts.clear(); offs.clear();
    if (l == 0) {
      counts.push_back(N * N * 6); offs.push_back((const void*)0);
    } else {
      int hx0 = (int)lroundf((pcx - phalf - ox) / s), hx1 = (int)lroundf((pcx + phalf - ox) / s);
      int hz0 = (int)lroundf((pcz - phalf - oz) / s), hz1 = (int)lroundf((pcz + phalf - oz) / s);
      hx0 = std::max(0, std::min(N, hx0)); hx1 = std::max(0, std::min(N, hx1));
      hz0 = std::max(0, std::min(N, hz0)); hz1 = std::max(0, std::min(N, hz1));
      if (hz0 > 0) { counts.push_back(hz0 * N * 6); offs.push_back((const void*)0); }
      if (hz1 < N) { counts.push_back((N - hz1) * N * 6); offs.push_back((const void*)((size_t)hz1 * N * 6 * 4)); }
      for (int r = hz0; r < hz1; r++) {
        if (hx0 > 0) { counts.push_back(hx0 * 6); offs.push_back((const void*)((size_t)(r * N) * 6 * 4)); }
        if (hx1 < N) { counts.push_back((N - hx1) * 6); offs.push_back((const void*)((size_t)(r * N + hx1) * 6 * 4)); }
      }
    }
    glMultiDrawElements(GL_TRIANGLES, counts.data(), GL_UNSIGNED_INT, offs.data(), (GLsizei)counts.size());
    pcx = cx; pcz = cz; phalf = half;
  }
}

void World::drawTerrain() {
  if (!ready) return;
  bindTextures();
  glEnable(GL_CULL_FACE);
  glCullFace(GL_BACK);
  glDisable(GL_BLEND);
  drawRings(shTerrain, false);
}
void World::drawRoofs() {
  if (!ready || roofMesh.empty()) return;
  bindTextures();
  shRoof.use();
  shRoof.i1("uHeight", 0); shRoof.i1("uNrm", 1); shRoof.i1("uPaint", 2); shRoof.i1("uDetail", 3);
  glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glDisable(GL_BLEND);
  for (auto& m : roofMesh) m.draw();
}
void World::drawWater() {
  if (!ready) return;
  bindTextures();
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  drawRings(shWater, true);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}
void World::drawSky() {
  shSky.use();
  glDisable(GL_CULL_FACE);
  glDepthMask(GL_FALSE);
  drawFullscreenTri();
  glDepthMask(GL_TRUE);
}
void World::drawClouds() {
  if (!ready || atmo.cloudCover < 0.02f) return;
  bindTextures();
  shCloud.use();
  shCloud.i1("uCloud", 4);
  shCloud.i1("uQ", cloudQuality);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(ringVao);
  // triangle strip quad from vertex ids
  static GLuint emptyVao = 0;
  if (!emptyVao) glGenVertexArrays(1, &emptyVao);
  glBindVertexArray(emptyVao);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}
void World::drawTrees() {
  if (!ready || treeGrid <= 0) return;
  bindTextures();
  shTree.use();
  shTree.i1("uHeight", 0); shTree.i1("uNrm", 1); shTree.i1("uPaint", 2);
  shTree.i1("uGrid", treeGrid);
  shTree.f1("uSp", treeSpacing);
  shTree.f2("uSnap", floorf(gEnv.cam[0] / treeSpacing), floorf(gEnv.cam[2] / treeSpacing));
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(treeMesh.vao);
  glDrawElementsInstanced(GL_TRIANGLES, treeMesh.nidx, GL_UNSIGNED_INT, nullptr, treeGrid * treeGrid);
}

// ---------------------------------------------------------------- atmosphere / camera env
Atmosphere makeAtmosphere(int tod, int wx, float az) {
  Atmosphere a;
  float el;
  switch (tod) {
    case TOD_MORNING: el = 17.f; a.sunCol = V3(3.0f, 2.35f, 1.7f); a.skyTop = V3(0.16f, 0.30f, 0.60f); a.skyHor = V3(0.88f, 0.74f, 0.62f); break;
    case TOD_DUSK: el = 5.5f; a.sunCol = V3(3.4f, 1.65f, 0.65f); a.skyTop = V3(0.09f, 0.13f, 0.34f); a.skyHor = V3(1.0f, 0.50f, 0.27f); break;
    case TOD_NIGHT: el = 38.f; a.sunCol = V3(0.16f, 0.21f, 0.40f); a.skyTop = V3(0.004f, 0.008f, 0.030f); a.skyHor = V3(0.030f, 0.042f, 0.085f); a.night = 1.f; break;
    default: el = 50.f; a.sunCol = V3(3.2f, 2.9f, 2.5f); a.skyTop = V3(0.07f, 0.20f, 0.58f); a.skyHor = V3(0.52f, 0.68f, 0.90f); break;
  }
  float e = el * DEG;
  a.sunDir = V3(cosf(e) * sinf(az), sinf(e), cosf(e) * cosf(az));
  switch (wx) {
    case WX_CLEAR: a.cloudCover = 0.16f; a.fogDensity = 0.000020f; break;
    case WX_SCATTERED: a.cloudCover = 0.36f; a.fogDensity = 0.000026f; break;
    case WX_OVERCAST: {
      a.cloudCover = 0.92f; a.fogDensity = 0.000034f;
      V3 g(0.42f, 0.45f, 0.5f);
      float k = tod == TOD_NIGHT ? 0.5f : 1.f;
      a.skyTop = vmix(a.skyTop, g * k, 0.6f); a.skyHor = vmix(a.skyHor, g * 1.25f * k, 0.55f);
      a.sunCol = a.sunCol * 0.45f; a.cloudAlt = 2600.f;
      break;
    }
    case WX_HAZE: {
      a.cloudCover = 0.3f; a.fogDensity = 0.000085f;
      a.skyHor = vmix(a.skyHor, V3(0.75f, 0.72f, 0.65f), 0.45f);
      break;
    }
  }
  return a;
}

void setCameraEnv(V3 pos, Q q, float fovy, float aspect, float time, float zn) {
  M4 P = mperspRevZ(fovy, aspect, zn);
  M4 V = mfromQ(qconj(q));
  M4 VP = mmul(P, V);
  memcpy(gEnv.VP, VP.m, sizeof gEnv.VP);
  const Atmosphere& a = gWorld.atmo;
  gEnv.cam[0] = pos.x; gEnv.cam[1] = pos.y; gEnv.cam[2] = pos.z; gEnv.cam[3] = time;
  auto set4 = [](float* d, V3 v, float w) { d[0] = v.x; d[1] = v.y; d[2] = v.z; d[3] = w; };
  set4(gEnv.sunDir, norm(a.sunDir), 0); set4(gEnv.sunCol, a.sunCol, 0);
  set4(gEnv.skyTop, a.skyTop, 0); set4(gEnv.skyHor, a.skyHor, 0);
  gEnv.fog[0] = a.fogDensity; gEnv.fog[1] = a.fogHeightFalloff; gEnv.fog[2] = a.cloudAlt; gEnv.fog[3] = a.cloudCover;
  float th = tanf(fovy * 0.5f);
  set4(gEnv.camR, qright(q) * (th * aspect), 0);
  set4(gEnv.camU, qup(q) * th, 0);
  set4(gEnv.camF, qfwd(q), 0);
  gEnv.misc[0] = (float)gWorld.theme; gEnv.misc[1] = a.night; gEnv.misc[2] = 0; gEnv.misc[3] = World::SIZE;
  gEnv.misc2[0] = gWorld.hMin; gEnv.misc2[1] = gWorld.hRange; gEnv.misc2[2] = 0; gEnv.misc2[3] = 0;
}
