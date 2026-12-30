#include "models.h"
#include <cstdio>
#include <map>

Model gModels[M_COUNT];
static Shader sMdl, sShadow;
static Mesh sDisc;
static GLint uModelLoc = -1, uTintLoc = -1, uOptLoc = -1;

// ------------------------------------------------------------------ builder
uint32_t MB::add(V3 p, V3 n) {
  Vtx x;
  x.p[0] = p.x; x.p[1] = p.y; x.p[2] = p.z;
  x.n[0] = n.x; x.n[1] = n.y; x.n[2] = n.z;
  V3 c = top;
  if (shade) c = vmix(belly, top, sat(n.y * 0.9f + 0.45f));
  x.c[0] = c.x; x.c[1] = c.y; x.c[2] = c.z;
  x.g = g; x.e = e;
  v.push_back(x);
  return (uint32_t)v.size() - 1;
}
void MB::tri(V3 a, V3 b, V3 c) {
  V3 n = cross(b - a, c - a);
  if (len2(n) < 1e-14f) return;
  n = norm(n);
  uint32_t i0 = add(a, n), i1 = add(b, n), i2 = add(c, n);
  idx.push_back(i0); idx.push_back(i1); idx.push_back(i2);
}
void MB::triN(V3 a, V3 b, V3 c, V3 na, V3 nb, V3 nc) {
  V3 fn = cross(b - a, c - a);
  if (len2(fn) < 1e-14f) return;
  if (dot(fn, na + nb + nc) < 0) { std::swap(b, c); std::swap(nb, nc); }
  uint32_t i0 = add(a, na), i1 = add(b, nb), i2 = add(c, nc);
  idx.push_back(i0); idx.push_back(i1); idx.push_back(i2);
}
void MB::quadN(V3 a, V3 b, V3 c, V3 d, V3 n) {
  V3 fn = cross(b - a, c - a) + cross(c - a, d - a);
  if (dot(fn, n) < 0) { std::swap(b, d); }
  uint32_t i0 = add(a, n), i1 = add(b, n), i2 = add(c, n), i3 = add(d, n);
  idx.push_back(i0); idx.push_back(i1); idx.push_back(i2);
  idx.push_back(i0); idx.push_back(i2); idx.push_back(i3);
}
void MB::boxRot(V3 c, V3 s, Q q) {
  V3 h = s * 0.5f;
  V3 p[8];
  for (int i = 0; i < 8; i++) p[i] = c + qrot(q, V3((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z));
  auto N = [&](V3 n) { return qrot(q, n); };
  quadN(p[1], p[3], p[7], p[5], N({1, 0, 0}));
  quadN(p[0], p[4], p[6], p[2], N({-1, 0, 0}));
  quadN(p[2], p[6], p[7], p[3], N({0, 1, 0}));
  quadN(p[0], p[1], p[5], p[4], N({0, -1, 0}));
  quadN(p[4], p[5], p[7], p[6], N({0, 0, 1}));
  quadN(p[0], p[2], p[3], p[1], N({0, 0, -1}));
}
void MB::box(V3 c, V3 s) { boxRot(c, s, Q()); }
void MB::cyl(V3 a, V3 b, float r0, float r1, int seg, bool capA, bool capB) {
  V3 ax = b - a;
  float L = len(ax);
  if (L < 1e-6f) return;
  ax = ax / L;
  V3 ref = fabsf(ax.y) < 0.9f ? V3(0, 1, 0) : V3(1, 0, 0);
  V3 u = norm(cross(ax, ref)), w = cross(ax, u);
  for (int i = 0; i < seg; i++) {
    float a0 = 2 * PI * i / seg, a1 = 2 * PI * (i + 1) / seg;
    V3 d0 = u * cosf(a0) + w * sinf(a0), d1 = u * cosf(a1) + w * sinf(a1);
    V3 n0 = norm(d0 * L + ax * (r0 - r1)), n1 = norm(d1 * L + ax * (r0 - r1));
    V3 p00 = a + d0 * r0, p01 = a + d1 * r0, p10 = b + d0 * r1, p11 = b + d1 * r1;
    triN(p00, p10, p01, n0, n0, n1);
    triN(p01, p10, p11, n1, n0, n1);
    if (capA && r0 > 0) triN(a, p00, p01, -ax, -ax, -ax);
    if (capB && r1 > 0) triN(b, p11, p10, ax, ax, ax);
  }
}
void MB::ellipsoid(V3 c, V3 r, int seg, int rings) {
  auto P = [&](int ri, int si) {
    float th = PI * ri / rings, ph = 2 * PI * si / seg;
    return V3(sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph));
  };
  for (int ri = 0; ri < rings; ri++)
    for (int si = 0; si < seg; si++) {
      V3 a = P(ri, si), b = P(ri + 1, si), cc = P(ri + 1, si + 1), d = P(ri, si + 1);
      auto W = [&](V3 n) { return c + V3(n.x * r.x, n.y * r.y, n.z * r.z); };
      auto Nn = [&](V3 n) { return norm(V3(n.x / r.x, n.y / r.y, n.z / r.z)); };
      triN(W(a), W(b), W(cc), Nn(a), Nn(b), Nn(cc));
      triN(W(a), W(cc), W(d), Nn(a), Nn(cc), Nn(d));
    }
}
void MB::loft(const std::vector<Sec>& s, int seg, bool capNose, bool capTail) {
  int n = (int)s.size();
  std::vector<V3> P(n * seg), N(n * seg);
  for (int i = 0; i < n; i++)
    for (int j = 0; j < seg; j++) {
      float a = 2 * PI * j / seg, ca = cosf(a), sa = sinf(a);
      float ex = 2.f / s[i].e;
      float x = s[i].cx + s[i].hw * sgn(ca) * powf(fabsf(ca), ex), y = s[i].cy + s[i].hh * sgn(sa) * powf(fabsf(sa), ex);
      P[i * seg + j] = V3(x, y, s[i].z);
    }
  for (int i = 0; i < n; i++)
    for (int j = 0; j < seg; j++) {
      V3 tr = P[i * seg + (j + 1) % seg] - P[i * seg + (j + seg - 1) % seg];
      V3 tl = P[std::min(i + 1, n - 1) * seg + j] - P[std::max(i - 1, 0) * seg + j];
      V3 nr = cross(tr, tl);
      V3 out = P[i * seg + j] - V3(s[i].cx, s[i].cy, s[i].z);
      if (len2(nr) < 1e-12f) nr = out;
      if (dot(nr, out) < 0) nr = -nr;
      N[i * seg + j] = norm(nr);
    }
  uint32_t base = (uint32_t)v.size();
  for (int k = 0; k < n * seg; k++) add(P[k], N[k]);
  auto tr = [&](uint32_t a, uint32_t b, uint32_t c) {
    V3 fn = cross(v.size() ? V3(v[b].p[0] - v[a].p[0], v[b].p[1] - v[a].p[1], v[b].p[2] - v[a].p[2]) : V3(), V3(v[c].p[0] - v[a].p[0], v[c].p[1] - v[a].p[1], v[c].p[2] - v[a].p[2]));
    V3 sn(v[a].n[0] + v[b].n[0] + v[c].n[0], v[a].n[1] + v[b].n[1] + v[c].n[1], v[a].n[2] + v[b].n[2] + v[c].n[2]);
    if (dot(fn, sn) < 0) std::swap(b, c);
    idx.push_back(a); idx.push_back(b); idx.push_back(c);
  };
  for (int i = 0; i + 1 < n; i++)
    for (int j = 0; j < seg; j++) {
      int j1 = (j + 1) % seg;
      uint32_t a = base + i * seg + j, b = base + (i + 1) * seg + j, c = base + (i + 1) * seg + j1, d = base + i * seg + j1;
      tr(a, b, c); tr(a, c, d);
    }
  auto cap = [&](int i, float dirz) {
    V3 c(s[i].cx, s[i].cy, s[i].z);
    for (int j = 0; j < seg; j++) {
      int j1 = (j + 1) % seg;
      V3 nn(0, 0, dirz);
      uint32_t ci = add(c, nn), a = add(P[i * seg + j], nn), b = add(P[i * seg + j1], nn);
      tr(ci, a, b);
    }
  };
  if (capNose && s[0].hw > 0.05f) cap(0, -1);
  if (capTail && s[n - 1].hw > 0.05f) cap(n - 1, 1);
}
void MB::panel(V3 root, V3 spanVec, V3 chordDir, V3 thickDir, float rc, float tc, float sweep, float thR, float thT,
               float s0, float s1, float f0, float f1, int ns) {
  std::vector<float> fs;
  static const float base[] = {0, 0.05f, 0.14f, 0.3f, 0.5f, 0.75f, 1.f};
  fs.push_back(f0);
  for (float b : base) if (b > f0 + 0.02f && b < f1 - 0.02f) fs.push_back(b);
  fs.push_back(f1);
  int nf = (int)fs.size();
  int nsx = ns + 1;
  auto prof = [](float f) { return std::min(1.f, 1.85f * sqrtf(std::max(f, 0.f)) * (1.f - std::min(f, 1.f))); };
  std::vector<V3> T(nsx * nf), B(nsx * nf);
  for (int k = 0; k < nsx; k++) {
    float s = s0 + (s1 - s0) * k / ns;
    V3 bs = root + spanVec * s + chordDir * (sweep * s);
    float ch = mixf(rc, tc, s), th = mixf(thR, thT, s) * 0.5f;
    for (int m = 0; m < nf; m++) {
      V3 p = bs + chordDir * (ch * fs[m]);
      float h = th * prof(fs[m]);
      T[k * nf + m] = p + thickDir * h;
      B[k * nf + m] = p - thickDir * h;
    }
  }
  auto normalAtGrid = [&](std::vector<V3>& G, int k, int m, bool topSide) {
    V3 dS = G[std::min(k + 1, nsx - 1) * nf + m] - G[std::max(k - 1, 0) * nf + m];
    V3 dC = G[k * nf + std::min(m + 1, nf - 1)] - G[k * nf + std::max(m - 1, 0)];
    V3 n = cross(dC, dS);
    if (len2(n) < 1e-14f) n = thickDir;
    n = norm(n);
    if (dot(n, thickDir) * (topSide ? 1.f : -1.f) < 0) n = -n;
    return n;
  };
  for (int k = 0; k + 1 < nsx; k++)
    for (int m = 0; m + 1 < nf; m++) {
      for (int side = 0; side < 2; side++) {
        std::vector<V3>& G = side == 0 ? T : B;
        bool ts = side == 0;
        V3 a = G[k * nf + m], b = G[(k + 1) * nf + m], c = G[(k + 1) * nf + m + 1], d = G[k * nf + m + 1];
        V3 na = normalAtGrid(G, k, m, ts), nb = normalAtGrid(G, k + 1, m, ts), nc = normalAtGrid(G, k + 1, m + 1, ts), nd = normalAtGrid(G, k, m + 1, ts);
        triN(a, b, c, na, nb, nc);
        triN(a, c, d, na, nc, nd);
      }
    }
  // end caps (tip, root) and chordwise edges
  auto edgeCap = [&](int kA, int mA, int kB, int mB, V3 n) {
    quadN(T[kA * nf + mA], T[kB * nf + mB], B[kB * nf + mB], B[kA * nf + mA], n);
  };
  V3 spanDir = norm(spanVec);
  for (int m = 0; m + 1 < nf; m++) { edgeCap(nsx - 1, m, nsx - 1, m + 1, spanDir); edgeCap(0, m, 0, m + 1, -spanDir); }
  if (f0 > 0.02f) for (int k = 0; k + 1 < nsx; k++) edgeCap(k, 0, k + 1, 0, -chordDir);
  if (f1 < 0.98f) for (int k = 0; k + 1 < nsx; k++) edgeCap(k, nf - 1, k + 1, nf - 1, chordDir);
}
void MB::mirror(Mark m) {
  size_t nv = v.size(), ni = idx.size();
  uint32_t off = (uint32_t)(nv - m.v);
  for (size_t i = m.v; i < nv; i++) { Vtx x = v[i]; x.p[0] = -x.p[0]; x.n[0] = -x.n[0]; v.push_back(x); }
  for (size_t i = m.i; i + 2 < ni + 0; i += 3) { idx.push_back(idx[i] + off); idx.push_back(idx[i + 2] + off); idx.push_back(idx[i + 1] + off); }
}
MB MB::mirroredCopy() const {
  MB o;
  o.v = v;
  for (auto& x : o.v) { x.p[0] = -x.p[0]; x.n[0] = -x.n[0]; }
  for (size_t i = 0; i + 2 < idx.size(); i += 3) { o.idx.push_back(idx[i]); o.idx.push_back(idx[i + 2]); o.idx.push_back(idx[i + 1]); }
  return o;
}
void MB::append(const MB& o, V3 pos, float yaw, float scale) {
  uint32_t off = (uint32_t)v.size();
  Q q = qaxis(V3(0, 1, 0), yaw);
  for (auto x : o.v) {
    V3 p = qrot(q, V3(x.p[0], x.p[1], x.p[2]) * scale) + pos, n = qrot(q, V3(x.n[0], x.n[1], x.n[2]));
    x.p[0] = p.x; x.p[1] = p.y; x.p[2] = p.z; x.n[0] = n.x; x.n[1] = n.y; x.n[2] = n.z;
    v.push_back(x);
  }
  for (auto i : o.idx) idx.push_back(i + off);
}
void MB::transform(const M4& m) {
  for (auto& x : v) {
    V3 p = mtransformPoint(m, V3(x.p[0], x.p[1], x.p[2]));
    V3 n(m.m[0] * x.n[0] + m.m[4] * x.n[1] + m.m[8] * x.n[2], m.m[1] * x.n[0] + m.m[5] * x.n[1] + m.m[9] * x.n[2], m.m[2] * x.n[0] + m.m[6] * x.n[1] + m.m[10] * x.n[2]);
    n = norm(n);
    x.p[0] = p.x; x.p[1] = p.y; x.p[2] = p.z; x.n[0] = n.x; x.n[1] = n.y; x.n[2] = n.z;
  }
}

// ------------------------------------------------------------------ shaders & draw
static const char* MDL_VS = R"GLSL(
layout(location=0) in vec3 aP; layout(location=1) in vec3 aN; layout(location=2) in vec3 aC; layout(location=3) in vec2 aGE;
uniform mat4 uModel;
out vec3 vN; out vec3 vC; out vec3 vWR; out vec2 vGE;
void main() {
  vec4 wp = uModel * vec4(aP, 1.0);
  vWR = wp.xyz; vN = mat3(uModel) * aN; vC = aC; vGE = aGE;
  gl_Position = uVP * vec4(wp.xyz, 1.0);
}
)GLSL";
static const char* MDL_FS = R"GLSL(
in vec3 vN; in vec3 vC; in vec3 vWR; in vec2 vGE;
uniform vec4 uTint; uniform vec4 uOpt;
out vec4 oc;
void main() {
  vec3 N = normalize(vN);
  float dist = length(vWR);
  vec3 V = -vWR / dist;
  vec3 albedo = vC * uTint.rgb * 0.60;
  float dmg = uTint.a;
  albedo *= 1.0 - 0.6 * dmg;
  float ndl = dot(N, uSunDir.xyz);
  float diff = max(ndl * 0.92 + 0.08, 0.0);
  vec3 amb = mix(uSkyHor.rgb * 0.40, uSkyTop.rgb * 0.75, N.y * 0.5 + 0.5);
  amb *= 0.65 + 0.35 * (N.y * 0.5 + 0.5);
  vec3 col = albedo * (uSunCol.rgb * diff + amb);
  float g = vGE.x;
  vec3 R = reflect(-V, N);
  vec3 Rr = R; if (Rr.y < 0.0) Rr.y = -Rr.y * 0.25;
  vec3 env = skyBase(normalize(Rr));
  float ndv = max(dot(N, V), 0.0);
  float fres = pow(1.0 - ndv, 4.0);
  vec3 H = normalize(uSunDir.xyz + V);
  float spec = pow(max(dot(N, H), 0.0), mix(10.0, 180.0, g)) * g * step(0.0, ndl);
  col += uSunCol.rgb * spec * 0.6 + env * g * (0.12 + 0.75 * fres) * mix(0.5, 1.0, g);
  col += vC * vGE.y * uOpt.x;
  col = applyFog(col, dist, -V, uCam.y + vWR.y);
  oc = vec4(col, uOpt.y);
}
)GLSL";
static const char* SHD_VS = R"GLSL(
layout(location=0) in vec3 aP;
uniform mat4 uModel; out vec3 vP;
void main() { vP = aP; gl_Position = uVP * vec4((uModel * vec4(aP, 1.0)).xyz, 1.0); }
)GLSL";
static const char* SHD_FS = R"GLSL(
in vec3 vP; uniform float uAlpha; out vec4 oc;
void main() { float r = length(vP.xz); oc = vec4(0.0, 0.0, 0.0, uAlpha * smoothstep(1.0, 0.35, r)); }
)GLSL";

static void buildDisc() {
  std::vector<Vtx> v; std::vector<uint32_t> id;
  Vtx c{}; v.push_back(c);
  for (int i = 0; i < 20; i++) { Vtx x{}; float a = 2 * PI * i / 20; x.p[0] = cosf(a); x.p[2] = sinf(a); v.push_back(x); }
  for (int i = 0; i < 20; i++) { id.push_back(0); id.push_back(1 + i); id.push_back(1 + (i + 1) % 20); }
  sDisc.upload(v, id);
}

void modelsBegin() {
  sMdl.use();
  uModelLoc = sMdl.loc("uModel"); uTintLoc = sMdl.loc("uTint"); uOptLoc = sMdl.loc("uOpt");
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_GEQUAL);
  glDepthMask(GL_TRUE);
  glEnable(GL_CULL_FACE);
  glCullFace(GL_BACK);
  glDisable(GL_BLEND);
}
void modelsEnd() { glDisable(GL_BLEND); glDepthMask(GL_TRUE); }

static inline void setU(const M4& m, V3 tint, float dmg, float emis, float alpha) {
  glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, m.m);
  glUniform4f(uTintLoc, tint.x, tint.y, tint.z, dmg);
  glUniform4f(uOptLoc, emis, alpha, 0, 0);
}
void drawMeshRel(const Mesh& m, V3 rel, Q q, V3 tint, float alpha, float emissive, float scale) {
  M4 mm = mmul(mfromQ(q, rel), mscale(V3(scale, scale, scale)));
  setU(mm, tint, 0, emissive, alpha);
  m.draw();
}

static M4 aboutPivot(const M4& base, V3 pivot, Q r) {
  M4 R = mfromQ(r);
  M4 m = mmul(mmul(mtranslate(pivot), R), mtranslate(-pivot));
  return mmul(base, m);
}

struct Glow { const Mesh* mesh; M4 m; float alpha; bool add; };
static std::vector<Glow> sGlow;

void drawModel(int id, V3 rel, Q q, const Anim& a, V3 tint, float dmg, float alpha, float scale) {
  Model& M = gModels[id];
  M4 base = mmul(mfromQ(q, rel), mscale(V3(scale, scale, scale)));
  bool blendDone = alpha < 0.99f;
  if (blendDone) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }
  std::vector<const Part*> late;
  for (const Part& p : M.parts) {
    M4 m = base;
    switch (p.role) {
      case R_BODY: if (a.cockpitView && (id == M_AH64 || id == M_UH60 || id == M_MI28)) continue; break;
      case R_CANOPY: if (a.cockpitView) continue; break;
      case R_ELEV_R: m = aboutPivot(base, p.pivot, qaxis(V3(1, 0, 0), -(a.elev * 0.5f + a.ail * 0.25f) * p.gain)); break;
      case R_ELEV_L: m = aboutPivot(base, p.pivot, qaxis(V3(1, 0, 0), -(a.elev * 0.5f - a.ail * 0.25f) * p.gain)); break;
      case R_AIL_R: m = aboutPivot(base, p.pivot, qaxis(V3(1, 0, 0), -a.ail * 0.45f * p.gain)); break;
      case R_AIL_L: m = aboutPivot(base, p.pivot, qaxis(V3(1, 0, 0), a.ail * 0.45f * p.gain)); break;
      case R_RUD_L: case R_RUD_R: m = aboutPivot(base, p.pivot, qaxis(V3(0, 1, 0), -a.rud * 0.45f * p.gain)); break;
      case R_GEAR_NOSE: if (a.gear < 0.02f) continue; m = aboutPivot(base, p.pivot, qaxis(V3(1, 0, 0), -(1 - a.gear) * 1.65f)); break;
      case R_GEAR_L: if (a.gear < 0.02f) continue; m = aboutPivot(base, p.pivot, qaxis(V3(0, 0, 1), (1 - a.gear) * 1.65f)); break;
      case R_GEAR_R: if (a.gear < 0.02f) continue; m = aboutPivot(base, p.pivot, qaxis(V3(0, 0, 1), -(1 - a.gear) * 1.65f)); break;
      case R_AIRBRAKE: m = aboutPivot(base, p.pivot, qaxis(p.axis, a.brake * 0.9f * p.gain)); break;
      case R_ROTOR: m = aboutPivot(base, p.pivot, qaxis(V3(0, 1, 0), a.rotor * p.gain)); break;
      case R_TAILROTOR: m = aboutPivot(base, p.pivot, qaxis(p.axis, a.tail * p.gain)); break;
      case R_PROP: m = aboutPivot(base, p.pivot, qaxis(V3(0, 0, -1), a.rotor * p.gain)); break;
      case R_TURRET: m = aboutPivot(base, p.pivot, qaxis(V3(0, 1, 0), a.turret)); break;
      case R_GUNBARREL: {
        M4 t = aboutPivot(base, p.pivot, qaxis(V3(0, 1, 0), a.turret));
        m = aboutPivot(t, p.pivot, qaxis(V3(1, 0, 0), a.gunElev));
        break;
      }
      case R_DISH: m = aboutPivot(base, p.pivot, qaxis(V3(0, 1, 0), a.dish)); break;
      case R_LAUNCHER: m = aboutPivot(base, p.pivot, qaxis(V3(1, 0, 0), a.gunElev)); break;
      case R_FLAME: case R_BLUR: late.push_back(&p); continue;
    }
    setU(m, tint, dmg, 1.f, alpha);
    p.mesh.draw();
  }
  for (const Part* p : late) {
    if (p->role == R_FLAME) {
      if (a.noFlame || a.ab < 0.02f) continue;
      float fl = 0.30f + a.ab * 0.50f;
      M4 m = mmul(mmul(base, mtranslate(p->pivot)), mscale(V3(0.8f + 0.2f * a.ab, 0.8f + 0.2f * a.ab, fl * (0.9f + 0.2f * sinf(a.rotor * 7.f + p->pivot.x * 9.f)))));
      sGlow.push_back({&p->mesh, m, 0.9f * sat(a.ab * 1.6f), true});
    } else if (a.throttle >= 0.1f) sGlow.push_back({&p->mesh, aboutPivot(base, p->pivot, qaxis(V3(0, 1, 0), a.rotor)), 0.16f * a.throttle * alpha, false});
  }
  if (blendDone) glDisable(GL_BLEND);
}

void drawModelGlow() {
  modelsBegin();
  glEnable(GL_BLEND); glDepthMask(GL_FALSE);
  for (auto& g : sGlow) {
    glBlendFunc(GL_SRC_ALPHA, g.add ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    setU(g.m, V3(1, 1, 1), 0, 1.f, g.alpha);
    g.mesh->draw();
  }
  sGlow.clear();
  modelsEnd();
}

// Pure light, added to the picture: a laser beam or an energy shield
static const char* LIGHT_VS = R"GLSL(
layout(location=0) in vec3 aP; layout(location=1) in vec3 aN;
uniform mat4 uModel; uniform mat3 uNorm; out vec3 vP; out vec3 vN; out vec3 vR;
void main() { vec4 w = uModel * vec4(aP, 1.0); vP = aP; vR = w.xyz; vN = uNorm * aN; gl_Position = uVP * w; }
)GLSL";
static const char* LIGHT_FS = R"GLSL(
in vec3 vP; in vec3 vN; in vec3 vR; uniform vec4 uCol; uniform vec4 uOpt; uniform vec3 uAxis; out vec4 oc;
float hexEdge(vec2 p) {
  vec2 s = vec2(1.0, 1.7320508);
  vec2 a = mod(p, s) - s * 0.5, b = mod(p - s * 0.5, s) - s * 0.5;
  vec2 g = abs(dot(a, a) < dot(b, b) ? a : b);
  return smoothstep(0.40, 0.49, max(g.x, dot(g, normalize(s))));
}
void main() {
  vec3 N = normalize(vN), V = vR;
  if (uOpt.x < 0.5) V -= uAxis * dot(V, uAxis);            // a beam is as bright seen along it as from the side
  float nv = abs(dot(N, normalize(V))), cover = 0.0;
  vec3 col;
  if (uOpt.x < 0.5) { col = mix(uCol.rgb, vec3(2.2), pow(nv, 5.0) * uOpt.y) * pow(nv, 1.6); cover = 0.8 * uOpt.y * nv; }
  else {
    float rim = pow(1.0 - nv, 2.2);
    vec2 q = vec2(atan(vP.x, -vP.z) * 3.8197, vP.y * 5.0);   // whole number of cells around
    float wave = smoothstep(0.16, 0.0, abs(fract(vP.z * 0.5 - uOpt.z * 0.6) - 0.5));
    float cell = hexEdge(q) * (1.0 - smoothstep(0.75, 0.95, abs(vP.y)));
    col = uCol.rgb * (rim * 0.9 + cell * (0.10 + 0.25 * wave + 1.2 * uOpt.y) + 0.03 + 0.5 * uOpt.y * rim);
  }
  oc = vec4(col * uCol.a * exp(-length(vR) * uFog.x), cover);
}
)GLSL";
static Shader sLight; static Mesh sBeam, sBall;
static void buildLight() {
  makeShader(sLight, "light", LIGHT_VS, LIGHT_FS);
  MB b; b.cyl(V3(0, 0, 0), V3(0, 0, -1), 1, 1, 12, false, false); sBeam.upload(b.v, b.idx);
  MB s; s.ellipsoid(V3(), V3(1, 1, 1), 32, 20); sBall.upload(s.v, s.idx);
}
static void lightDraw(const Mesh& mesh, V3 pos, Q q, V3 sc, V3 col, float a, float o0, float o1, float o2) {
  sLight.use();
  M4 m = mmul(mfromQ(q, pos), mscale(sc)), n = mmul(mfromQ(q), mscale(V3(1.f / sc.x, 1.f / sc.y, 1.f / sc.z)));
  float n3[9] = {n.m[0], n.m[1], n.m[2], n.m[4], n.m[5], n.m[6], n.m[8], n.m[9], n.m[10]};
  glUniformMatrix4fv(sLight.loc("uModel"), 1, GL_FALSE, m.m); glUniformMatrix3fv(sLight.loc("uNorm"), 1, GL_FALSE, n3);
  glUniform4f(sLight.loc("uCol"), col.x, col.y, col.z, a); glUniform4f(sLight.loc("uOpt"), o0, o1, o2, 0);
  V3 ax = qfwd(q); glUniform3f(sLight.loc("uAxis"), ax.x, ax.y, ax.z);
  glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE); glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
  mesh.draw();
  glDepthMask(GL_TRUE); glDisable(GL_BLEND);
}
void drawBeam(V3 a, V3 b, float w, V3 col) {
  V3 d = b - a; float L = len(d); if (L < 0.5f) return;
  Q q = qlook(d / L);
  lightDraw(sBeam, a, q, V3(w * 4.f, w * 4.f, L), col, 0.55f, 0, 0, 0);
  lightDraw(sBeam, a, q, V3(w, w, L), col, 1.6f, 0, 1, 0);
}
void drawShield(V3 rel, Q q, V3 radii, V3 col, float hit, float time) { lightDraw(sBall, rel, q, radii, col, 1.f, 1, hit, time); }

void drawBlobShadow(V3 rel, float yaw, float len, float wid, float alpha) {
  sShadow.use();
  M4 m = mmul(mmul(mtranslate(rel), mfromQ(qaxis(V3(0, 1, 0), yaw))), mscale(V3(wid, 1, len)));
  glUniformMatrix4fv(sShadow.loc("uModel"), 1, GL_FALSE, m.m);
  glUniform1f(sShadow.loc("uAlpha"), alpha);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  sDisc.draw();
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  sMdl.use();
  glEnable(GL_CULL_FACE);
}

// defined in models_air.cpp / models_ground.cpp
void buildAircraftModels();
void buildGroundModels();

void modelsInit() {
  makeShader(sMdl, "model", MDL_VS, MDL_FS);
  makeShader(sShadow, "blob", SHD_VS, SHD_FS);
  buildDisc();
  buildLight();
  buildAircraftModels();
  buildGroundModels();
}
