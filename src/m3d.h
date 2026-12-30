// Minimal 3D math: vectors, quaternions, 4x4 matrices (column-major, OpenGL style)
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>

constexpr float PI = 3.14159265358979f;
constexpr float DEG = PI / 180.0f;
constexpr float RAD = 180.0f / PI;

inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline float sat(float x) { return clampf(x, 0.f, 1.f); }
inline float smooth(float a, float b, float x) { float t = sat((x - a) / (b - a)); return t * t * (3.f - 2.f * t); }
inline float sgn(float x) { return x < 0 ? -1.f : 1.f; }
inline float wrapPi(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }

struct V3 {
  float x = 0, y = 0, z = 0;
  V3() {}
  V3(float a, float b, float c) : x(a), y(b), z(c) {}
  V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  V3 operator*(float s) const { return {x * s, y * s, z * s}; }
  V3 operator/(float s) const { float i = 1.f / s; return {x * i, y * i, z * i}; }
  V3 operator-() const { return {-x, -y, -z}; }
  V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
  V3& operator-=(const V3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
  V3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
};
inline V3 operator*(float s, const V3& v) { return v * s; }
inline float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len2(const V3& a) { return dot(a, a); }
inline float len(const V3& a) { return sqrtf(dot(a, a)); }
inline V3 norm(const V3& a) { float l = len(a); return l > 1e-9f ? a * (1.f / l) : V3(0, 0, 0); }
inline V3 vmix(const V3& a, const V3& b, float t) { return a + (b - a) * t; }
inline float dist(const V3& a, const V3& b) { return len(a - b); }
inline float dist2d(const V3& a, const V3& b) { float dx = a.x - b.x, dz = a.z - b.z; return sqrtf(dx * dx + dz * dz); }
inline V3 vclampLen(V3 v, float m) { float l = len(v); return l > m ? v * (m / l) : v; }

struct V2 { float x = 0, y = 0; V2() {} V2(float a, float b) : x(a), y(b) {} };

struct Q {
  float w = 1, x = 0, y = 0, z = 0;
  Q() {}
  Q(float w_, float x_, float y_, float z_) : w(w_), x(x_), y(y_), z(z_) {}
};
inline Q qmul(const Q& a, const Q& b) {
  return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
          a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}
inline Q qconj(const Q& q) { return {q.w, -q.x, -q.y, -q.z}; }
inline Q qnorm(const Q& q) {
  float l = sqrtf(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
  if (l < 1e-12f) return Q();
  float i = 1.f / l;
  return {q.w * i, q.x * i, q.y * i, q.z * i};
}
inline V3 qrot(const Q& q, const V3& v) {
  V3 u(q.x, q.y, q.z);
  V3 t = cross(u, v) * 2.f;
  return v + t * q.w + cross(u, t);
}
inline Q qaxis(V3 a, float ang) {
  a = norm(a);
  float s = sinf(ang * 0.5f);
  return {cosf(ang * 0.5f), a.x * s, a.y * s, a.z * s};
}
// quaternion from yaw (around +Y), pitch (around +X), roll (around local forward -Z, positive = roll right)
inline Q qeuler(float yaw, float pitch, float roll) {
  Q qy = qaxis({0, 1, 0}, yaw), qp = qaxis({1, 0, 0}, pitch), qr = qaxis({0, 0, -1}, roll);
  return qnorm(qmul(qy, qmul(qp, qr)));
}
// build quaternion from orthonormal basis (columns right, up, back)
inline Q qbasis(V3 r, V3 u, V3 b) {
  float m00 = r.x, m01 = u.x, m02 = b.x, m10 = r.y, m11 = u.y, m12 = b.y, m20 = r.z, m21 = u.z, m22 = b.z;
  float tr = m00 + m11 + m22;
  Q q;
  if (tr > 0) { float s = sqrtf(tr + 1.f) * 2; q = {0.25f * s, (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s}; }
  else if (m00 > m11 && m00 > m22) { float s = sqrtf(1.f + m00 - m11 - m22) * 2; q = {(m21 - m12) / s, 0.25f * s, (m01 + m10) / s, (m02 + m20) / s}; }
  else if (m11 > m22) { float s = sqrtf(1.f + m11 - m00 - m22) * 2; q = {(m02 - m20) / s, (m01 + m10) / s, 0.25f * s, (m12 + m21) / s}; }
  else { float s = sqrtf(1.f + m22 - m00 - m11) * 2; q = {(m10 - m01) / s, (m02 + m20) / s, (m12 + m21) / s, 0.25f * s}; }
  return qnorm(q);
}
// orientation looking along 'fwd' with given approximate up
inline Q qlook(V3 fwd, V3 up = V3(0, 1, 0)) {
  fwd = norm(fwd);
  V3 r = cross(fwd, up);
  if (len2(r) < 1e-8f) r = V3(1, 0, 0);
  r = norm(r);
  V3 u = cross(r, fwd);
  return qbasis(r, u, -fwd);
}
inline Q qslerp(Q a, Q b, float t) {
  float d = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
  if (d < 0) { b = {-b.w, -b.x, -b.y, -b.z}; d = -d; }
  if (d > 0.9995f) return qnorm({a.w + (b.w - a.w) * t, a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t});
  float th = acosf(d), s = sinf(th);
  float wa = sinf((1 - t) * th) / s, wb = sinf(t * th) / s;
  return {a.w * wa + b.w * wb, a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb};
}
inline V3 qfwd(const Q& q) { return qrot(q, V3(0, 0, -1)); }
inline V3 qup(const Q& q) { return qrot(q, V3(0, 1, 0)); }
inline V3 qright(const Q& q) { return qrot(q, V3(1, 0, 0)); }
// integrate body-frame angular velocity w for dt
inline Q qintegrate(const Q& q, const V3& wBody, float dt) {
  float a = len(wBody) * dt;
  if (a < 1e-9f) return q;
  return qnorm(qmul(q, qaxis(wBody, a)));
}

struct M4 {
  float m[16];
  M4() { memset(m, 0, sizeof m); m[0] = m[5] = m[10] = m[15] = 1; }
};
inline M4 mmul(const M4& a, const M4& b) {
  M4 r;
  for (int c = 0; c < 4; c++)
    for (int rr = 0; rr < 4; rr++) {
      float s = 0;
      for (int k = 0; k < 4; k++) s += a.m[k * 4 + rr] * b.m[c * 4 + k];
      r.m[c * 4 + rr] = s;
    }
  return r;
}
inline M4 mtranslate(V3 t) { M4 r; r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r; }
inline M4 mscale(V3 s) { M4 r; r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; return r; }
inline M4 mfromQ(const Q& q, V3 t = V3()) {
  M4 r;
  float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z, xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z, wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
  r.m[0] = 1 - 2 * (yy + zz); r.m[1] = 2 * (xy + wz); r.m[2] = 2 * (xz - wy);
  r.m[4] = 2 * (xy - wz); r.m[5] = 1 - 2 * (xx + zz); r.m[6] = 2 * (yz + wx);
  r.m[8] = 2 * (xz + wy); r.m[9] = 2 * (yz - wx); r.m[10] = 1 - 2 * (xx + yy);
  r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
  return r;
}
// reverse-Z infinite far projection (use with glClipControl ZERO_TO_ONE, depth func GREATER)
inline M4 mperspRevZ(float fovy, float aspect, float zn) {
  M4 r; memset(r.m, 0, sizeof r.m);
  float f = 1.f / tanf(fovy * 0.5f);
  r.m[0] = f / aspect; r.m[5] = f; r.m[10] = 0; r.m[11] = -1; r.m[14] = zn; r.m[15] = 0;
  return r;
}
inline V3 mtransformPoint(const M4& a, V3 p) {
  return {a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12], a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13], a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14]};
}

// ---------- RNG / hash ----------
struct Rng {
  uint64_t s;
  Rng(uint64_t seed = 1) : s(seed * 6364136223846793005ULL + 1442695040888963407ULL) { next(); next(); }
  uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)(s >> 16); }
  float f() { return (next() & 0xFFFFFF) / 16777216.f; }
  float range(float a, float b) { return a + (b - a) * f(); }
  int irange(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); }
  bool chance(float p) { return f() < p; }
};
inline uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x;
}
inline float hashf(int x, int y, uint32_t seed = 0) { return (hash32(x * 73856093u ^ y * 19349663u ^ seed * 83492791u) & 0xFFFFFF) / 16777216.f; }
