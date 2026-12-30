// Aircraft and helicopter models (all procedural)
#include "models.h"

static Mesh up(const MB& mb) { Mesh m; m.upload(mb.v, mb.idx); return m; }
static void part(Model& M, const MB& mb, Role r, V3 pivot = V3(), V3 axis = V3(0, 1, 0), float gain = 1) {
  Part p; p.mesh = up(mb); p.role = r; p.pivot = pivot; p.axis = axis; p.gain = gain;
  M.parts.push_back(p);
}
static const V3 GLASS(0.03f, 0.05f, 0.08f);
static const V3 DARK(0.06f, 0.06f, 0.07f);

static MB flameMB(float r, float L) {
  MB f;
  f.color(V3(1.0f, 0.85f, 0.55f), 0, 2.6f);
  f.cyl(V3(0, 0, 0), V3(0, 0, L * 0.3f), r, r * 0.85f, 8, false, false);
  f.color(V3(1.0f, 0.5f, 0.15f), 0, 2.2f);
  f.cyl(V3(0, 0, L * 0.3f), V3(0, 0, L * 0.7f), r * 0.85f, r * 0.55f, 8, false, false);
  f.color(V3(0.8f, 0.25f, 0.08f), 0, 1.6f);
  f.cyl(V3(0, 0, L * 0.7f), V3(0, 0, L), r * 0.55f, 0.f, 8, false, false);
  return f;
}

// ---- cockpit helpers (all geometry relative to the pilot eye; forward is -Z)
static void gauge(MB& c, V3 p, float r, V3 face, V3 needle) {
  c.color(V3(0.02f, 0.02f, 0.022f), 0.3f);
  c.cyl(p, p + V3(0, 0, 0.012f), r * 1.18f, r * 1.18f, 14, true, true);          // bezel
  c.color(face, 0.4f, 0.55f);
  c.cyl(p + V3(0, 0, 0.012f), p + V3(0, 0, 0.016f), r, r, 14, true, true);       // lit face
  c.color(needle, 0.2f, 1.2f);
  c.box(p + V3(r * 0.25f, r * 0.25f, 0.02f), V3(r * 0.06f, r * 0.7f, 0.004f));
}
static void screen(MB& c, V3 p, float w, float h, V3 glow) {
  c.color(V3(0.018f, 0.018f, 0.02f), 0.3f);
  c.box(p, V3(w + 0.03f, h + 0.03f, 0.02f));
  c.color(glow, 0.5f, 0.8f);
  c.box(p + V3(0, 0, 0.012f), V3(w, h, 0.006f));
  c.color(glow * 1.7f, 0.5f, 1.4f);
  c.box(p + V3(0, h * 0.18f, 0.016f), V3(w * 0.8f, 0.006f, 0.003f));
  c.box(p + V3(-w * 0.2f, -h * 0.12f, 0.016f), V3(0.006f, h * 0.45f, 0.003f));
  c.box(p + V3(w * 0.2f, -h * 0.05f, 0.016f), V3(w * 0.3f, 0.006f, 0.003f));
}
static void stickAndPedals(MB& c, V3 eye, float lateral, bool jetSide) {
  c.color(V3(0.07f, 0.07f, 0.075f), 0.3f);
  float sx = jetSide ? 0.0f : lateral;
  c.cyl(V3(sx, eye.y - 1.0f, eye.z - 0.35f), V3(sx, eye.y - 0.5f, eye.z - 0.42f), 0.022f, 0.02f, 8, false, false);
  c.color(V3(0.03f, 0.03f, 0.032f), 0.4f);
  c.cyl(V3(sx, eye.y - 0.5f, eye.z - 0.42f), V3(sx, eye.y - 0.42f, eye.z - 0.43f), 0.03f, 0.034f, 8, true, true);
  c.color(V3(0.5f, 0.05f, 0.04f), 0.3f, 0.4f);
  c.box(V3(sx, eye.y - 0.44f, eye.z - 0.47f), V3(0.02f, 0.015f, 0.012f));
}

// Cockpit interior frame for fixed-wing aircraft
static void cockpitJet(Model& M, V3 eye, float w) {
  MB c;
  float ey = eye.y, ez = eye.z;
  // glare shield + instrument coaming
  c.color(V3(0.04f, 0.042f, 0.046f), 0.25f);
  c.boxRot(V3(0, ey - 0.4f, ez - 1.02f), V3(w * 1.9f, 0.035f, 0.2f), qaxis(V3(1, 0, 0), 0.1f));
  c.boxRot(V3(0, ey - 0.68f, ez - 1.04f), V3(w * 1.9f, 0.5f, 0.07f), qaxis(V3(1, 0, 0), -0.35f));   // instrument panel face
  c.box(V3(0, ey - 0.98f, ez - 0.85f), V3(w * 1.9f, 0.3f, 0.7f));
  // HUD combiner frame
  c.color(V3(0.03f, 0.03f, 0.033f), 0.4f);
  c.box(V3(0, ey - 0.3f, ez - 0.98f), V3(0.3f, 0.02f, 0.06f));
  // displays and gauges
  screen(c, V3(-w * 0.52f, ey - 0.58f, ez - 1.0f), w * 0.78f, 0.17f, V3(0.03f, 0.22f, 0.15f));
  screen(c, V3(w * 0.52f, ey - 0.58f, ez - 1.0f), w * 0.78f, 0.17f, V3(0.03f, 0.18f, 0.22f));
  gauge(c, V3(0, ey - 0.55f, ez - 1.01f), 0.04f, V3(0.12f, 0.18f, 0.12f), V3(1.f, 0.7f, 0.2f));
  gauge(c, V3(0, ey - 0.68f, ez - 1.04f), 0.032f, V3(0.12f, 0.15f, 0.2f), V3(1.f, 0.9f, 0.3f));
  gauge(c, V3(-w * 0.52f, ey - 0.76f, ez - 1.05f), 0.028f, V3(0.15f, 0.12f, 0.1f), V3(1.f, 0.4f, 0.2f));
  gauge(c, V3(w * 0.52f, ey - 0.76f, ez - 1.05f), 0.028f, V3(0.15f, 0.12f, 0.1f), V3(1.f, 0.4f, 0.2f));
  // side consoles (throttle on the left)
  c.color(V3(0.05f, 0.052f, 0.056f), 0.25f);
  for (int sd = -1; sd <= 1; sd += 2) c.box(V3(sd * (w * 1.02f), ey - 0.55f, ez + 0.1f), V3(0.2f, 0.18f, 1.5f));
  c.color(V3(0.03f, 0.03f, 0.032f), 0.4f);
  c.cyl(V3(-w * 0.95f, ey - 0.45f, ez - 0.2f), V3(-w * 0.95f, ey - 0.45f, ez - 0.52f), 0.02f, 0.016f, 8, true, true);
  c.color(V3(0.15f, 0.6f, 0.2f), 0.3f, 0.9f);
  c.box(V3(-w * 1.0f, ey - 0.45f, ez + 0.15f), V3(0.08f, 0.01f, 0.18f));
  stickAndPedals(c, eye, 0, true);
  // seat back / headrest and ejection handle
  c.color(V3(0.06f, 0.06f, 0.065f), 0.3f);
  c.box(V3(0, ey - 0.12f, ez + 0.62f), V3(0.46f, 0.8f, 0.12f));
  c.box(V3(0, ey + 0.35f, ez + 0.6f), V3(0.3f, 0.16f, 0.1f));
  // canopy rails: thin sill rails and rear bow only
  c.color(V3(0.07f, 0.075f, 0.08f), 0.4f);
  auto bow = [&](float z, float hw, float top) {
    int N = 12;
    V3 prev(-hw, ey - 0.3f, z);
    for (int i = 1; i <= N; i++) {
      float a = PI * i / N;
      V3 p(-cosf(a) * hw, ey - 0.3f + sinf(a) * (top + 0.3f), z);
      c.cyl(prev, p, 0.016f, 0.016f, 5, false, false);
      prev = p;
    }
  };
  bow(ez - 1.2f, w * 1.0f, 0.72f);
  bow(ez + 0.6f, w * 1.0f, 0.78f);
  for (int sd = -1; sd <= 1; sd += 2) c.cyl(V3(sd * w * 1.0f, ey - 0.3f, ez - 1.2f), V3(sd * w * 1.0f, ey - 0.3f, ez + 1.4f), 0.018f, 0.018f, 5, false, false);
  M.cockpit = up(c);
  M.hasCockpit = true;
  M.eye = eye;
}

static void cockpitHeli(Model& M, V3 eye, float w) {
  MB c;
  float ey = eye.y, ez = eye.z;
  c.color(V3(0.04f, 0.042f, 0.046f), 0.25f);
  // coaming and panel
  c.boxRot(V3(0, ey - 0.52f, ez - 1.0f), V3(w * 2.0f, 0.035f, 0.2f), qaxis(V3(1, 0, 0), 0.12f));
  c.boxRot(V3(0, ey - 0.8f, ez - 1.02f), V3(w * 1.9f, 0.5f, 0.06f), qaxis(V3(1, 0, 0), -0.3f));
  c.box(V3(0, ey - 1.1f, ez - 0.85f), V3(w * 2.0f, 0.35f, 0.8f));
  // instruments: two MFDs and a cluster of round gauges
  screen(c, V3(-w * 0.5f, ey - 0.72f, ez - 1.03f), w * 0.62f, 0.2f, V3(0.03f, 0.22f, 0.14f));
  screen(c, V3(w * 0.5f, ey - 0.72f, ez - 1.03f), w * 0.62f, 0.2f, V3(0.03f, 0.2f, 0.2f));
  const V3 faces[3] = {V3(0.14f, 0.18f, 0.12f), V3(0.12f, 0.15f, 0.2f), V3(0.18f, 0.14f, 0.1f)};
  for (int i = 0; i < 6; i++) {
    float gx = (-0.5f + (i % 3) * 0.5f) * w * 0.55f, gy = ey - 0.64f - (i / 3) * 0.1f - 0.02f;
    gauge(c, V3(gx, gy, ez - 1.05f - 0.012f * (i / 3)), 0.03f, faces[i % 3], V3(1.f, 0.8f, 0.25f));
  }
  // overhead panel and thin windshield frame
  c.color(V3(0.05f, 0.052f, 0.056f), 0.3f);
  c.box(V3(0, ey + 0.52f, ez - 0.35f), V3(w * 1.2f, 0.06f, 0.5f));
  c.color(V3(0.15f, 0.6f, 0.2f), 0.3f, 0.9f);
  for (int i = 0; i < 4; i++) c.box(V3(-0.15f + i * 0.1f, ey + 0.485f, ez - 0.45f), V3(0.04f, 0.006f, 0.05f));
  c.color(V3(0.06f, 0.062f, 0.066f), 0.35f);
  for (int sd = -1; sd <= 1; sd += 2) {
    c.cyl(V3(sd * w * 1.12f, ey - 0.4f, ez - 0.95f), V3(sd * w * 1.05f, ey + 0.52f, ez - 0.7f), 0.018f, 0.018f, 5, false, false);   // A-pillar
    c.cyl(V3(sd * w * 1.05f, ey + 0.52f, ez - 0.7f), V3(sd * w * 1.0f, ey + 0.55f, ez + 1.4f), 0.02f, 0.02f, 5, false, false);
    c.cyl(V3(sd * w * 1.12f, ey - 0.4f, ez - 0.95f), V3(sd * w * 1.12f, ey - 0.4f, ez + 1.4f), 0.02f, 0.02f, 5, false, false);     // door sill
  }
  c.cyl(V3(-w * 1.05f, ey + 0.52f, ez - 0.7f), V3(w * 1.05f, ey + 0.52f, ez - 0.7f), 0.02f, 0.02f, 5, false, false);
  // collective (left), cyclic (centre), pedals
  stickAndPedals(c, eye, 0, true);
  c.color(V3(0.06f, 0.06f, 0.065f), 0.3f);
  c.cyl(V3(-w * 0.9f, ey - 0.95f, ez + 0.1f), V3(-w * 0.9f, ey - 0.5f, ez - 0.45f), 0.02f, 0.018f, 8, false, false);
  c.color(V3(0.03f, 0.03f, 0.032f), 0.4f);
  c.cyl(V3(-w * 0.9f, ey - 0.5f, ez - 0.45f), V3(-w * 0.9f, ey - 0.48f, ez - 0.55f), 0.03f, 0.028f, 8, true, true);
  c.color(V3(0.04f, 0.04f, 0.045f), 0.3f);
  for (int sd = -1; sd <= 1; sd += 2) c.box(V3(sd * 0.16f, ey - 1.05f, ez - 0.55f), V3(0.12f, 0.05f, 0.2f));
  // pilot seat back
  c.color(V3(0.06f, 0.06f, 0.065f), 0.3f);
  c.box(V3(0, ey - 0.2f, ez + 0.65f), V3(0.5f, 0.85f, 0.12f));
  M.cockpit = up(c);
  M.hasCockpit = true;
  M.eye = eye;
}

static void wheel(MB& m, V3 c, float r, float wd) {
  m.color(V3(0.04f, 0.04f, 0.045f), 0.15f);
  m.cyl(c - V3(wd * 0.5f, 0, 0), c + V3(wd * 0.5f, 0, 0), r, r, 10, true, true);
  m.color(V3(0.4f, 0.4f, 0.42f), 0.5f);
  m.cyl(c - V3(wd * 0.52f, 0, 0), c + V3(wd * 0.52f, 0, 0), r * 0.55f, r * 0.55f, 8, true, true);
}
static void strut(MB& m, V3 a, V3 b, float r) { m.color(V3(0.62f, 0.64f, 0.66f), 0.7f); m.cyl(a, b, r, r, 6, false, false); }

// =============================================================== F-16 style multirole fighter
static void buildF16(Model& M) {
  M.name = "F-16C Viper"; M.length = 15; M.span = 9.9f; M.radius = 9;
  V3 T(0.30f, 0.33f, 0.38f), B(0.56f, 0.59f, 0.64f);
  MB b;
  b.shaded(T, B, 0.35f);
  b.loft({{-7.5f, 0, 0, 0.02f, 0.02f, 2}, {-7.0f, 0, 0, 0.20f, 0.20f, 2.2f}, {-6.2f, 0, 0.02f, 0.42f, 0.40f, 2.3f}, {-5.0f, 0, 0.05f, 0.60f, 0.52f, 2.4f},
          {-3.5f, 0, 0.08f, 0.72f, 0.58f, 2.5f}, {-1.5f, 0, 0.08f, 0.84f, 0.66f, 2.6f}, {1.0f, 0, 0.06f, 0.88f, 0.68f, 2.6f}, {3.5f, 0, 0.02f, 0.80f, 0.62f, 2.5f},
          {5.5f, 0, 0, 0.62f, 0.54f, 2.4f}, {7.0f, 0, 0, 0.52f, 0.5f, 2.2f}, {7.4f, 0, 0, 0.5f, 0.48f, 2}}, 16);
  b.color(V3(0.12f, 0.12f, 0.13f), 0.4f);
  b.cyl(V3(0, 0, -7.45f), V3(0, 0, -6.4f), 0.05f, 0.3f, 8, false, false);  // radome tip
  b.shaded(T, B, 0.3f);
  b.box(V3(0, -0.78f, -2.5f), V3(1.1f, 0.62f, 2.6f));        // chin intake
  b.color(DARK, 0.2f);
  b.box(V3(0, -0.78f, -3.82f), V3(0.9f, 0.45f, 0.06f));
  b.shaded(T, B, 0.3f);
  b.box(V3(0, 0.78f, 2.5f), V3(0.35f, 0.18f, 4.2f));         // dorsal spine
  // wings
  b.shaded(T, B, 0.3f);
  auto mk = b.mark();
  b.panel(V3(0.5f, -0.2f, -1.0f), V3(4.45f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 5.3f, 1.2f, 3.6f, 0.32f, 0.09f, 0, 1, 0, 0.75f, 2);
  b.panel(V3(0.5f, -0.2f, -1.0f), V3(4.45f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 5.3f, 1.2f, 3.6f, 0.32f, 0.09f, 0, 0.3f, 0.75f, 1, 1);
  b.mirror(mk);
  // wingtip rails
  b.color(V3(0.25f, 0.26f, 0.28f), 0.3f);
  mk = b.mark();
  b.box(V3(4.98f, -0.2f, 1.3f), V3(0.08f, 0.1f, 3.2f));
  b.mirror(mk);
  // horizontal tail root fairing & fin
  b.shaded(T, B, 0.3f);
  b.panel(V3(0, 0.55f, 2.9f), V3(0, 2.6f, 0), V3(0, 0, 1), V3(1, 0, 0), 3.9f, 1.5f, 2.1f, 0.22f, 0.1f, 0, 1, 0, 0.72f, 2);
  b.color(V3(0.12f, 0.12f, 0.13f), 0.5f);
  b.cyl(V3(0, 0, 7.0f), V3(0, 0, 7.9f), 0.52f, 0.44f, 12, false, false);
  b.color(V3(0.3f, 0.12f, 0.05f), 0.5f);
  b.cyl(V3(0, 0, 7.6f), V3(0, 0, 7.92f), 0.43f, 0.38f, 12, true, false);
  b.shaded(T, B, 0.3f);
  b.panel(V3(0.5f, -0.35f, 5.0f), V3(0.9f, -0.5f, 0.3f), V3(0, 0, 1), V3(0, 1, 0), 1.8f, 1.0f, 0.4f, 0.1f, 0.06f);  // ventral
  mk = b.mark();
  b.panel(V3(0.5f, -0.35f, 5.0f), V3(0.9f, -0.5f, 0.3f), V3(0, 0, 1), V3(0, 1, 0), 1.8f, 1.0f, 0.4f, 0.1f, 0.06f);
  b.mirror(mk);
  M.body = b;
  part(M, b, R_BODY);
  // canopy
  MB cn; cn.color(GLASS, 1.0f);
  cn.loft({{-4.8f, 0, 0.62f, 0.05f, 0.05f, 2}, {-4.2f, 0, 0.66f, 0.30f, 0.26f, 2}, {-3.2f, 0, 0.7f, 0.46f, 0.46f, 2}, {-2.0f, 0, 0.7f, 0.48f, 0.46f, 2},
           {-0.9f, 0, 0.66f, 0.36f, 0.34f, 2}, {-0.1f, 0, 0.6f, 0.08f, 0.1f, 2}}, 12, false, false);
  part(M, cn, R_CANOPY);
  // control surfaces
  MB ar; ar.shaded(T, B, 0.3f);
  ar.panel(V3(0.5f, -0.2f, -1.0f), V3(4.45f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 5.3f, 1.2f, 3.6f, 0.32f, 0.09f, 0.3f, 0.95f, 0.75f, 1, 1);
  V3 ap(3.4f, -0.2f, 3.3f);
  part(M, ar, R_AIL_R, ap);
  part(M, ar.mirroredCopy(), R_AIL_L, V3(-ap.x, ap.y, ap.z));
  MB st; st.shaded(T, B, 0.3f);
  st.panel(V3(0.45f, -0.15f, 4.5f), V3(2.4f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 2.8f, 1.0f, 1.6f, 0.16f, 0.07f, 0, 1, 0, 1, 2);
  part(M, st, R_ELEV_R, V3(1.0f, -0.15f, 5.4f));
  part(M, st.mirroredCopy(), R_ELEV_L, V3(-1.0f, -0.15f, 5.4f));
  MB rd; rd.shaded(T, B, 0.3f);
  rd.panel(V3(0, 0.55f, 2.9f), V3(0, 2.6f, 0), V3(0, 0, 1), V3(1, 0, 0), 3.9f, 1.5f, 2.1f, 0.22f, 0.1f, 0.12f, 1, 0.72f, 1, 1);
  part(M, rd, R_RUD_R, V3(0, 1.8f, 5.9f));
  // gear
  MB ng; strut(ng, V3(0, -0.5f, -3.4f), V3(0, -1.72f, -3.4f), 0.05f); wheel(ng, V3(0, -1.7f, -3.4f), 0.24f, 0.16f);
  part(M, ng, R_GEAR_NOSE, V3(0, -0.5f, -3.4f));
  MB mg; strut(mg, V3(1.0f, -0.5f, 1.2f), V3(1.0f, -1.6f, 1.2f), 0.07f); wheel(mg, V3(1.0f, -1.6f, 1.2f), 0.34f, 0.22f);
  part(M, mg, R_GEAR_R, V3(1.0f, -0.5f, 1.2f));
  part(M, mg.mirroredCopy(), R_GEAR_L, V3(-1.0f, -0.5f, 1.2f));
  MB bk; bk.shaded(T * 0.9f, B * 0.9f, 0.3f);
  bk.box(V3(0, 0.62f, 5.9f), V3(0.75f, 0.06f, 1.1f));
  part(M, bk, R_AIRBRAKE, V3(0, 0.62f, 6.4f), V3(1, 0, 0), 1.f);
  MB fl = flameMB(0.42f, 4.8f);
  part(M, fl, R_FLAME, V3(0, 0, 7.9f));
  M.exhaust = {V3(0, 0, 7.9f)};
  M.gearPts = {V3(0, -1.95f, -3.4f), V3(-1.0f, -1.95f, 1.2f), V3(1.0f, -1.95f, 1.2f)};
  M.muzzle = V3(-0.45f, 0.05f, -6.2f);
  M.hp = {{V3(4.98f, -0.22f, -0.2f), 0}, {V3(-4.98f, -0.22f, -0.2f), 0}, {V3(2.1f, -0.5f, 0.4f), 1}, {V3(-2.1f, -0.5f, 0.4f), 1}, {V3(3.3f, -0.45f, 0.9f), 1}, {V3(-3.3f, -0.45f, 0.9f), 1}, {V3(0, -0.9f, 0.8f), 2}};
  cockpitJet(M, V3(0, 1.0f, -3.1f), 0.42f);
}

// =============================================================== F-22 style stealth fighter
static void buildF22(Model& M) {
  M.name = "F-22 Raptor"; M.length = 18.9f; M.span = 13.6f; M.radius = 11;
  V3 T(0.20f, 0.22f, 0.25f), B(0.33f, 0.35f, 0.39f);
  MB b; b.shaded(T, B, 0.45f);
  b.loft({{-9.4f, 0, 0, 0.02f, 0.02f, 2.2f}, {-8.8f, 0, -0.05f, 0.30f, 0.18f, 2.6f}, {-7.5f, 0, -0.05f, 0.75f, 0.40f, 3}, {-5.5f, 0, 0, 1.15f, 0.60f, 3}, {-3.5f, 0, 0.05f, 1.40f, 0.70f, 3},
          {-1.0f, 0, 0.05f, 1.60f, 0.72f, 3}, {2.0f, 0, 0.05f, 1.65f, 0.70f, 3}, {5.0f, 0, 0, 1.50f, 0.62f, 3}, {7.5f, 0, 0, 1.25f, 0.55f, 3}, {9.2f, 0, 0, 1.1f, 0.5f, 3}}, 16);
  auto mk = b.mark();
  b.box(V3(1.3f, -0.05f, -3.4f), V3(0.8f, 0.95f, 3.2f));
  b.color(DARK, 0.2f);
  b.box(V3(1.3f, -0.05f, -5.02f), V3(0.7f, 0.8f, 0.06f));
  b.mirror(mk);
  b.shaded(T, B, 0.45f);
  mk = b.mark();
  b.panel(V3(1.0f, -0.15f, -1.5f), V3(5.8f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 7.2f, 1.9f, 4.9f, 0.34f, 0.1f, 0, 1, 0, 0.78f, 2);
  b.panel(V3(1.0f, -0.15f, -1.5f), V3(5.8f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 7.2f, 1.9f, 4.9f, 0.34f, 0.1f, 0, 0.4f, 0.78f, 1, 1);
  b.mirror(mk);
  // twin canted fins (fixed part)
  mk = b.mark();
  b.panel(V3(1.45f, 0.55f, 3.9f), V3(1.45f, 2.85f, 0), V3(0, 0, 1), V3(0.89f, -0.45f, 0), 4.6f, 2.0f, 2.6f, 0.2f, 0.1f, 0, 1, 0, 0.7f, 2);
  b.mirror(mk);
  b.color(V3(0.1f, 0.1f, 0.11f), 0.5f);
  mk = b.mark();
  b.box(V3(0.9f, 0, 9.3f), V3(1.05f, 0.8f, 0.9f));
  b.mirror(mk);
  M.body = b;
  part(M, b, R_BODY);
  MB cn; cn.color(GLASS, 1.0f);
  cn.loft({{-6.8f, 0, 0.42f, 0.05f, 0.05f, 2}, {-6.2f, 0, 0.5f, 0.30f, 0.24f, 2}, {-5.0f, 0, 0.62f, 0.52f, 0.42f, 2}, {-3.6f, 0, 0.64f, 0.56f, 0.42f, 2}, {-2.4f, 0, 0.58f, 0.3f, 0.3f, 2}, {-1.8f, 0, 0.5f, 0.06f, 0.08f, 2}}, 12, false, false);
  part(M, cn, R_CANOPY);
  MB ar; ar.shaded(T, B, 0.45f);
  ar.panel(V3(1.0f, -0.15f, -1.5f), V3(5.8f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 7.2f, 1.9f, 4.9f, 0.34f, 0.1f, 0.4f, 0.96f, 0.78f, 1, 1);
  V3 ap(4.1f, -0.15f, 4.3f);
  part(M, ar, R_AIL_R, ap); part(M, ar.mirroredCopy(), R_AIL_L, V3(-ap.x, ap.y, ap.z));
  MB st; st.shaded(T, B, 0.45f);
  st.panel(V3(1.2f, -0.1f, 5.4f), V3(3.2f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 3.5f, 1.4f, 2.0f, 0.18f, 0.08f, 0, 1, 0, 1, 2);
  part(M, st, R_ELEV_R, V3(1.8f, -0.1f, 6.9f)); part(M, st.mirroredCopy(), R_ELEV_L, V3(-1.8f, -0.1f, 6.9f));
  MB rd; rd.shaded(T, B, 0.45f);
  rd.panel(V3(1.45f, 0.55f, 3.9f), V3(1.45f, 2.85f, 0), V3(0, 0, 1), V3(0.89f, -0.45f, 0), 4.6f, 2.0f, 2.6f, 0.2f, 0.1f, 0.1f, 1, 0.7f, 1, 1);
  part(M, rd, R_RUD_R, V3(2.2f, 2.1f, 7.9f)); part(M, rd.mirroredCopy(), R_RUD_L, V3(-2.2f, 2.1f, 7.9f));
  MB ng; strut(ng, V3(0, -0.5f, -5.6f), V3(0, -1.72f, -5.6f), 0.05f); wheel(ng, V3(0, -1.7f, -5.6f), 0.24f, 0.16f);
  part(M, ng, R_GEAR_NOSE, V3(0, -0.5f, -5.6f));
  MB mg; strut(mg, V3(1.5f, -0.5f, 1.6f), V3(1.5f, -1.6f, 1.6f), 0.07f); wheel(mg, V3(1.5f, -1.6f, 1.6f), 0.34f, 0.22f);
  part(M, mg, R_GEAR_R, V3(1.5f, -0.5f, 1.6f)); part(M, mg.mirroredCopy(), R_GEAR_L, V3(-1.5f, -0.5f, 1.6f));
  MB fl = flameMB(0.42f, 5.2f);
  part(M, fl, R_FLAME, V3(0.85f, 0, 9.75f)); part(M, fl, R_FLAME, V3(-0.85f, 0, 9.75f));
  M.exhaust = {V3(0.85f, 0, 9.75f), V3(-0.85f, 0, 9.75f)};
  M.gearPts = {V3(0, -1.95f, -5.6f), V3(-1.5f, -1.95f, 1.6f), V3(1.5f, -1.95f, 1.6f)};
  M.muzzle = V3(1.1f, 0.2f, -5.5f);
  M.hp = {{V3(3.4f, -0.4f, 1.0f), 1}, {V3(-3.4f, -0.4f, 1.0f), 1}};
  cockpitJet(M, V3(0, 0.98f, -4.2f), 0.45f);
}

// =============================================================== A-10 style attack plane
static void buildA10(Model& M) {
  M.name = "A-10C Warthog"; M.length = 16.3f; M.span = 17.5f; M.radius = 12;
  V3 T(0.20f, 0.25f, 0.18f), B(0.36f, 0.39f, 0.36f);
  MB b; b.shaded(T, B, 0.25f);
  b.loft({{-8.1f, 0, -0.1f, 0.02f, 0.02f, 2}, {-7.7f, 0, -0.1f, 0.25f, 0.25f, 2.2f}, {-6.8f, 0, -0.05f, 0.55f, 0.5f, 2.3f}, {-5.5f, 0, 0.05f, 0.75f, 0.75f, 2.3f}, {-3.5f, 0, 0.15f, 0.85f, 0.9f, 2.4f},
          {-1.0f, 0, 0.15f, 0.9f, 0.95f, 2.4f}, {2.0f, 0, 0.2f, 0.85f, 0.85f, 2.4f}, {5.0f, 0, 0.3f, 0.6f, 0.65f, 2.3f}, {7.5f, 0, 0.45f, 0.3f, 0.45f, 2.2f}, {8.1f, 0, 0.5f, 0.2f, 0.4f, 2}}, 14);
  b.color(V3(0.16f, 0.16f, 0.17f), 0.5f);
  b.cyl(V3(0, -0.45f, -7.0f), V3(0, -0.45f, -9.4f), 0.15f, 0.12f, 10, false, true);
  b.shaded(T, B, 0.25f);
  b.cyl(V3(0, -0.45f, -6.0f), V3(0, -0.45f, -7.0f), 0.45f, 0.2f, 10, false, false);
  auto mk = b.mark();
  b.panel(V3(0.7f, 0.1f, -0.7f), V3(8.0f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 3.9f, 2.4f, 0.6f, 0.55f, 0.22f, 0, 1, 0, 0.72f, 3);
  b.panel(V3(0.7f, 0.1f, -0.7f), V3(8.0f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 3.9f, 2.4f, 0.6f, 0.55f, 0.22f, 0, 0.5f, 0.72f, 1, 2);
  b.mirror(mk);
  // engine nacelles
  mk = b.mark();
  b.shaded(T * 0.9f, B, 0.3f);
  b.cyl(V3(1.55f, 1.0f, 1.2f), V3(1.55f, 1.0f, 7.6f), 0.66f, 0.55f, 12, false, false);
  b.color(DARK, 0.2f);
  b.cyl(V3(1.55f, 1.0f, 1.18f), V3(1.55f, 1.0f, 1.3f), 0.55f, 0.55f, 12, true, true);
  b.color(V3(0.12f, 0.1f, 0.1f), 0.5f);
  b.cyl(V3(1.55f, 1.0f, 7.5f), V3(1.55f, 1.0f, 7.9f), 0.55f, 0.46f, 12, false, true);
  b.shaded(T, B, 0.25f);
  b.box(V3(1.15f, 0.55f, 3.5f), V3(0.5f, 0.2f, 4.0f));   // pylon
  b.mirror(mk);
  // twin fins
  b.shaded(T, B, 0.25f);
  mk = b.mark();
  b.panel(V3(3.6f, 1.3f, 6.2f), V3(0, 2.9f, 0), V3(0, 0, 1), V3(1, 0, 0), 2.8f, 1.7f, 0.9f, 0.2f, 0.12f, 0, 1, 0, 0.65f, 2);
  b.mirror(mk);
  M.body = b;
  part(M, b, R_BODY);
  MB cn; cn.color(GLASS, 1.0f);
  cn.loft({{-5.9f, 0, 0.95f, 0.05f, 0.05f, 2}, {-5.4f, 0, 1.0f, 0.38f, 0.32f, 2}, {-4.2f, 0, 1.05f, 0.56f, 0.52f, 2}, {-2.8f, 0, 1.05f, 0.58f, 0.54f, 2}, {-1.8f, 0, 1.0f, 0.4f, 0.4f, 2}, {-1.2f, 0, 0.95f, 0.1f, 0.12f, 2}}, 12, false, false);
  part(M, cn, R_CANOPY);
  MB ar; ar.shaded(T, B, 0.25f);
  ar.panel(V3(0.7f, 0.1f, -0.7f), V3(8.0f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 3.9f, 2.4f, 0.6f, 0.55f, 0.22f, 0.5f, 0.97f, 0.72f, 1, 1);
  V3 ap(6.3f, 0.1f, 3.0f);
  part(M, ar, R_AIL_R, ap); part(M, ar.mirroredCopy(), R_AIL_L, V3(-ap.x, ap.y, ap.z));
  MB st; st.shaded(T, B, 0.25f);
  st.panel(V3(0.0f, 1.45f, 6.5f), V3(3.6f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 2.3f, 1.8f, 0.3f, 0.2f, 0.12f, 0, 1, 0, 1, 2);
  part(M, st, R_ELEV_R, V3(1.8f, 1.45f, 7.3f)); part(M, st.mirroredCopy(), R_ELEV_L, V3(-1.8f, 1.45f, 7.3f));
  MB rd; rd.shaded(T, B, 0.25f);
  rd.panel(V3(3.6f, 1.3f, 6.2f), V3(0, 2.9f, 0), V3(0, 0, 1), V3(1, 0, 0), 2.8f, 1.7f, 0.9f, 0.2f, 0.12f, 0.1f, 1, 0.65f, 1, 1);
  part(M, rd, R_RUD_R, V3(3.6f, 2.6f, 8.2f)); part(M, rd.mirroredCopy(), R_RUD_L, V3(-3.6f, 2.6f, 8.2f));
  MB ng; strut(ng, V3(0, -0.6f, -5.8f), V3(0, -1.72f, -5.8f), 0.06f); wheel(ng, V3(0, -1.7f, -5.8f), 0.26f, 0.18f);
  part(M, ng, R_GEAR_NOSE, V3(0, -0.6f, -5.8f));
  MB mg; strut(mg, V3(2.4f, -0.3f, 0.3f), V3(2.4f, -1.55f, 0.3f), 0.09f); wheel(mg, V3(2.4f, -1.55f, 0.3f), 0.38f, 0.28f);
  part(M, mg, R_GEAR_R, V3(2.4f, -0.3f, 0.3f)); part(M, mg.mirroredCopy(), R_GEAR_L, V3(-2.4f, -0.3f, 0.3f));
  M.exhaust = {};
  M.gearPts = {V3(0, -1.95f, -5.8f), V3(-2.4f, -1.95f, 0.3f), V3(2.4f, -1.95f, 0.3f)};
  M.muzzle = V3(0, -0.45f, -9.4f);
  M.hp = {{V3(2.3f, -0.15f, 0.1f), 1}, {V3(-2.3f, -0.15f, 0.1f), 1}, {V3(3.6f, -0.1f, 0.2f), 1}, {V3(-3.6f, -0.1f, 0.2f), 1}, {V3(5.0f, -0.05f, 0.4f), 1}, {V3(-5.0f, -0.05f, 0.4f), 1}, {V3(6.4f, 0.0f, 0.6f), 0}, {V3(-6.4f, 0.0f, 0.6f), 0}};
  cockpitJet(M, V3(0, 1.45f, -4.9f), 0.5f);
}

// =============================================================== Su-27 style enemy fighter
static void buildFlanker(Model& M) {
  M.name = "Su-27 Flanker"; M.length = 21.9f; M.span = 14.7f; M.radius = 12;
  V3 T(0.27f, 0.33f, 0.30f), B(0.46f, 0.50f, 0.53f);
  MB b; b.shaded(T, B, 0.35f);
  b.loft({{-10.9f, 0, 0, 0.02f, 0.02f, 2}, {-10.2f, 0, 0, 0.26f, 0.24f, 2.2f}, {-8.5f, 0, 0, 0.62f, 0.48f, 2.5f}, {-6.0f, 0, 0.1f, 0.9f, 0.65f, 2.7f}, {-3.0f, 0, 0.1f, 1.25f, 0.75f, 3},
          {0.0f, 0, 0.05f, 1.55f, 0.72f, 3}, {4.0f, 0, 0.0f, 1.55f, 0.66f, 3}, {8.0f, 0, 0.0f, 1.1f, 0.55f, 3}, {10.0f, 0, 0, 0.75f, 0.5f, 3}}, 16);
  b.color(V3(0.1f, 0.1f, 0.1f), 0.5f);
  b.cyl(V3(0, 0, -10.6f), V3(0, 0, -12.4f), 0.025f, 0.02f, 5, false, false);  // pitot
  auto mk = b.mark();
  b.shaded(T, B, 0.35f);
  b.cyl(V3(1.25f, -0.35f, -2.5f), V3(1.25f, -0.35f, 9.0f), 0.75f, 0.62f, 12, false, false);   // engine nacelle
  b.color(DARK, 0.2f);
  b.box(V3(1.25f, -0.4f, -2.55f), V3(1.2f, 1.1f, 0.06f));
  b.color(V3(0.12f, 0.12f, 0.12f), 0.5f);
  b.cyl(V3(1.25f, -0.35f, 8.8f), V3(1.25f, -0.35f, 10.3f), 0.62f, 0.55f, 12, false, false);
  b.shaded(T, B, 0.35f);
  b.panel(V3(1.2f, -0.05f, -1.8f), V3(6.1f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 7.4f, 1.8f, 4.4f, 0.4f, 0.1f, 0, 1, 0, 0.78f, 2);
  b.panel(V3(1.2f, -0.05f, -1.8f), V3(6.1f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 7.4f, 1.8f, 4.4f, 0.4f, 0.1f, 0, 0.4f, 0.78f, 1, 1);
  b.panel(V3(1.8f, 0.4f, 6.0f), V3(0, 3.6f, 0), V3(0, 0, 1), V3(1, 0, 0), 4.8f, 2.0f, 2.8f, 0.22f, 0.1f, 0, 1, 0, 0.7f, 2);
  b.panel(V3(1.0f, 0.2f, -6.5f), V3(0.7f, 0, 0.0f), V3(0, 0, 1), V3(0, 1, 0), 3.2f, 0.8f, 0.4f, 0.1f, 0.05f);  // strake
  b.mirror(mk);
  // red stars
  b.color(V3(0.7f, 0.04f, 0.04f), 0.2f);
  for (int s = -1; s <= 1; s += 2) { b.ellipsoid(V3(s * 5.0f, 0.12f, 1.8f), V3(0.55f, 0.03f, 0.55f), 8, 3); b.boxRot(V3(s * 2.3f, 1.6f, 7.8f), V3(0.02f, 0.9f, 0.9f), Q()); }
  M.body = b;
  part(M, b, R_BODY);
  MB cn; cn.color(GLASS, 1.0f);
  cn.loft({{-7.6f, 0, 0.55f, 0.05f, 0.05f, 2}, {-7.0f, 0, 0.68f, 0.35f, 0.28f, 2}, {-5.6f, 0, 0.82f, 0.62f, 0.5f, 2}, {-3.8f, 0, 0.84f, 0.66f, 0.52f, 2}, {-2.2f, 0, 0.76f, 0.4f, 0.4f, 2}, {-1.5f, 0, 0.7f, 0.08f, 0.1f, 2}}, 12, false, false);
  part(M, cn, R_CANOPY);
  MB ar; ar.shaded(T, B, 0.35f);
  ar.panel(V3(1.2f, -0.05f, -1.8f), V3(6.1f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 7.4f, 1.8f, 4.4f, 0.4f, 0.1f, 0.4f, 0.96f, 0.78f, 1, 1);
  V3 ap(4.5f, -0.05f, 3.8f);
  part(M, ar, R_AIL_R, ap); part(M, ar.mirroredCopy(), R_AIL_L, V3(-ap.x, ap.y, ap.z));
  MB st; st.shaded(T, B, 0.35f);
  st.panel(V3(1.0f, 0.0f, 7.4f), V3(3.4f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 3.4f, 1.3f, 1.8f, 0.18f, 0.08f, 0, 1, 0, 1, 2);
  part(M, st, R_ELEV_R, V3(1.8f, 0, 8.4f)); part(M, st.mirroredCopy(), R_ELEV_L, V3(-1.8f, 0, 8.4f));
  MB rd; rd.shaded(T, B, 0.35f);
  rd.panel(V3(1.8f, 0.4f, 6.0f), V3(0, 3.6f, 0), V3(0, 0, 1), V3(1, 0, 0), 4.8f, 2.0f, 2.8f, 0.22f, 0.1f, 0.1f, 1, 0.7f, 1, 1);
  part(M, rd, R_RUD_R, V3(1.8f, 2.2f, 10.2f)); part(M, rd.mirroredCopy(), R_RUD_L, V3(-1.8f, 2.2f, 10.2f));
  MB ng; strut(ng, V3(0, -0.5f, -6.0f), V3(0, -1.75f, -6.0f), 0.06f); wheel(ng, V3(0, -1.75f, -6.0f), 0.25f, 0.2f);
  part(M, ng, R_GEAR_NOSE, V3(0, -0.5f, -6.0f));
  MB mg; strut(mg, V3(1.6f, -0.6f, 1.0f), V3(1.6f, -1.65f, 1.0f), 0.08f); wheel(mg, V3(1.6f, -1.65f, 1.0f), 0.35f, 0.24f);
  part(M, mg, R_GEAR_R, V3(1.6f, -0.6f, 1.0f)); part(M, mg.mirroredCopy(), R_GEAR_L, V3(-1.6f, -0.6f, 1.0f));
  MB fl = flameMB(0.5f, 5.5f);
  part(M, fl, R_FLAME, V3(1.25f, -0.35f, 10.3f)); part(M, fl, R_FLAME, V3(-1.25f, -0.35f, 10.3f));
  M.exhaust = {V3(1.25f, -0.35f, 10.3f), V3(-1.25f, -0.35f, 10.3f)};
  M.gearPts = {V3(0, -1.95f, -6.0f), V3(-1.6f, -1.95f, 1.0f), V3(1.6f, -1.95f, 1.0f)};
  M.muzzle = V3(0.9f, 0.1f, -6.0f);
  M.hp = {{V3(3.2f, -0.2f, 0.8f), 1}, {V3(-3.2f, -0.2f, 0.8f), 1}, {V3(5.0f, -0.1f, 1.2f), 1}, {V3(-5.0f, -0.1f, 1.2f), 1}};
}

// =============================================================== attack helicopters (Apache / Mi-28)
static void buildAttackHeli(Model& M, bool enemy) {
  M.name = enemy ? "Mi-28 Havoc" : "AH-64 Apache"; M.length = 15; M.span = 5.8f; M.radius = 8.5f;
  V3 T = enemy ? V3(0.20f, 0.24f, 0.20f) : V3(0.23f, 0.26f, 0.19f), B = enemy ? V3(0.30f, 0.33f, 0.28f) : V3(0.30f, 0.32f, 0.25f);
  MB b; b.shaded(T, B, 0.3f);
  b.loft({{-5.3f, 0, 0.1f, 0.03f, 0.03f, 2}, {-5.0f, 0, 0.0f, 0.34f, 0.34f, 2.2f}, {-4.0f, 0, 0.15f, 0.5f, 0.68f, 2.4f}, {-2.5f, 0, 0.3f, 0.6f, 0.82f, 2.6f}, {-0.5f, 0, 0.42f, 0.78f, 0.9f, 2.6f},
          {1.5f, 0, 0.42f, 0.82f, 0.86f, 2.6f}, {3.0f, 0, 0.42f, 0.62f, 0.7f, 2.4f}, {4.0f, 0, 0.5f, 0.38f, 0.5f, 2.3f}}, 12);
  b.loft({{3.5f, 0, 0.62f, 0.38f, 0.46f, 2.2f}, {6.0f, 0, 0.72f, 0.28f, 0.36f, 2.2f}, {8.4f, 0, 0.85f, 0.2f, 0.3f, 2.2f}, {9.2f, 0, 0.95f, 0.16f, 0.3f, 2}}, 10);
  b.color(V3(0.08f, 0.08f, 0.09f), 0.4f);
  b.box(V3(0, -0.15f, -5.35f), V3(0.55f, 0.45f, 0.5f));           // sensor turret
  b.cyl(V3(0, -0.8f, -3.2f), V3(0, -0.8f, -5.1f), 0.06f, 0.05f, 8, false, true);   // chin gun
  b.box(V3(0, -0.72f, -3.4f), V3(0.35f, 0.25f, 0.6f));
  b.shaded(T, B, 0.3f);
  auto mk = b.mark();
  b.cyl(V3(0.8f, 1.15f, -0.9f), V3(0.8f, 1.15f, 2.7f), 0.4f, 0.34f, 10, true, false);   // engine nacelles
  b.color(V3(0.1f, 0.09f, 0.09f), 0.5f);
  b.cyl(V3(0.8f, 1.15f, 2.6f), V3(0.82f, 1.15f, 3.2f), 0.3f, 0.22f, 8, false, true);
  b.shaded(T, B, 0.3f);
  b.panel(V3(0.7f, 0.25f, -0.4f), V3(2.4f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 1.4f, 1.1f, 0.1f, 0.16f, 0.1f);  // stub wing
  b.color(V3(0.2f, 0.2f, 0.2f), 0.3f);
  b.cyl(V3(1.0f, -0.2f, 1.6f), V3(1.0f, -1.35f, 1.6f), 0.06f, 0.06f, 6, false, false);    // main gear
  b.cyl(V3(1.0f, -0.55f, 1.0f), V3(1.0f, -1.0f, 0.2f), 0.05f, 0.05f, 6, false, false);
  b.mirror(mk);
  wheel(b, V3(1.0f, -1.2f, 0.4f), 0.3f, 0.2f); wheel(b, V3(-1.0f, -1.2f, 0.4f), 0.3f, 0.2f);
  b.shaded(T, B, 0.3f);
  b.panel(V3(0, 0.95f, 7.7f), V3(0, 1.8f, 0.2f), V3(0, 0, 1), V3(1, 0, 0), 1.8f, 1.0f, 0.9f, 0.14f, 0.1f);   // fin
  b.panel(V3(0, 0.75f, 6.9f), V3(1.7f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 1.1f, 0.8f, 0.2f, 0.1f, 0.07f);      // stab
  mk = b.mark();
  b.panel(V3(0, 0.75f, 6.9f), V3(1.7f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 1.1f, 0.8f, 0.2f, 0.1f, 0.07f);
  b.mirror(mk);
  b.color(V3(0.2f, 0.2f, 0.2f), 0.3f);
  b.cyl(V3(0, 0.7f, 6.9f), V3(0, -0.8f, 7.1f), 0.05f, 0.05f, 6, false, false);
  wheel(b, V3(0, -0.85f, 7.1f), 0.2f, 0.12f);
  b.color(V3(0.12f, 0.12f, 0.13f), 0.4f);
  b.cyl(V3(0, 1.2f, 0.2f), V3(0, 2.05f, 0.2f), 0.13f, 0.1f, 8, true, true);        // mast
  b.cyl(V3(0, 2.0f, 0.2f), V3(0, 2.28f, 0.2f), 0.28f, 0.28f, 8, true, true);       // hub
  if (enemy) { b.color(V3(0.7f, 0.04f, 0.04f), 0.2f); b.box(V3(0.9f, 0.9f, 2.0f), V3(0.02f, 0.6f, 0.6f)); b.box(V3(-0.9f, 0.9f, 2.0f), V3(0.02f, 0.6f, 0.6f)); }
  M.body = b;
  part(M, b, R_BODY);
  MB cn; cn.color(GLASS, 1.0f);
  cn.loft({{-4.9f, 0, 0.35f, 0.05f, 0.05f, 2}, {-4.5f, 0, 0.45f, 0.38f, 0.3f, 2}, {-3.6f, 0, 0.7f, 0.5f, 0.42f, 2}, {-2.9f, 0, 0.78f, 0.4f, 0.35f, 2}}, 10, false, false);
  cn.loft({{-3.0f, 0, 1.0f, 0.1f, 0.1f, 2}, {-2.6f, 0, 1.12f, 0.48f, 0.4f, 2}, {-1.6f, 0, 1.2f, 0.55f, 0.46f, 2}, {-0.6f, 0, 1.12f, 0.4f, 0.36f, 2}, {-0.2f, 0, 1.0f, 0.1f, 0.1f, 2}}, 10, false, false);
  part(M, cn, R_CANOPY);
  // rotor blades
  MB rot; rot.color(V3(0.08f, 0.08f, 0.09f), 0.25f);
  for (int k = 0; k < 4; k++) {
    float a = k * PI * 0.5f;
    rot.boxRot(V3(cosf(a) * 3.9f, 2.2f, sinf(a) * 3.9f), V3(7.0f, 0.04f, 0.5f), qaxis(V3(0, 1, 0), -a));
  }
  part(M, rot, R_ROTOR, V3(0, 2.2f, 0.2f));
  MB blur; blur.color(V3(0.12f, 0.12f, 0.13f), 0);
  blur.cyl(V3(0, 2.2f, 0.2f), V3(0, 2.21f, 0.2f), 7.3f, 7.3f, 20, true, true);
  part(M, blur, R_BLUR, V3(0, 2.2f, 0.2f));
  MB tr; tr.color(V3(0.1f, 0.1f, 0.1f), 0.3f);
  tr.box(V3(-0.28f, 1.35f, 9.0f), V3(0.03f, 2.6f, 0.28f)); tr.box(V3(-0.28f, 1.35f, 9.0f), V3(0.03f, 0.28f, 2.6f));
  part(M, tr, R_TAILROTOR, V3(-0.28f, 1.35f, 9.0f), V3(1, 0, 0));
  M.exhaust = {};
  M.gearPts = {V3(0, -1.4f, 7.1f), V3(-1.0f, -1.5f, 0.4f), V3(1.0f, -1.5f, 0.4f)};
  M.muzzle = V3(0, -0.8f, -5.1f);
  M.hp = {{V3(1.9f, 0.18f, -0.1f), 1}, {V3(-1.9f, 0.18f, -0.1f), 1}, {V3(2.7f, 0.18f, -0.1f), 1}, {V3(-2.7f, 0.18f, -0.1f), 1}, {V3(1.2f, 0.12f, -0.1f), 1}, {V3(-1.2f, 0.12f, -0.1f), 1}};
  cockpitHeli(M, V3(0, 1.3f, -1.9f), 0.5f);
}

// =============================================================== UH-60 style utility helicopter
static void buildUH60(Model& M) {
  M.name = "UH-60 Black Hawk"; M.length = 19.5f; M.span = 5.5f; M.radius = 10;
  V3 T(0.19f, 0.22f, 0.16f), B(0.26f, 0.29f, 0.22f);
  MB b; b.shaded(T, B, 0.28f);
  b.loft({{-5.6f, 0, 0.1f, 0.05f, 0.05f, 2}, {-5.2f, 0, 0.15f, 0.55f, 0.55f, 2.4f}, {-4.4f, 0, 0.3f, 0.95f, 0.9f, 3}, {-2.5f, 0, 0.35f, 1.2f, 1.05f, 3.4f}, {0, 0, 0.4f, 1.25f, 1.1f, 3.4f},
          {2.5f, 0, 0.45f, 1.2f, 1.05f, 3.2f}, {4.2f, 0, 0.6f, 0.8f, 0.8f, 2.8f}}, 14);
  b.loft({{3.8f, 0, 0.8f, 0.6f, 0.62f, 2.4f}, {6.5f, 0, 1.0f, 0.38f, 0.5f, 2.3f}, {9.0f, 0, 1.4f, 0.22f, 0.42f, 2.2f}, {10.0f, 0, 1.9f, 0.16f, 0.5f, 2.1f}}, 10);
  b.color(DARK, 0.3f);
  for (int s = -1; s <= 1; s += 2) { b.box(V3(s * 1.255f, 0.5f, 0.6f), V3(0.02f, 0.9f, 1.5f)); b.box(V3(s * 1.255f, 0.5f, -1.4f), V3(0.02f, 0.9f, 1.4f)); }
  b.shaded(T, B, 0.28f);
  b.panel(V3(0, 1.9f, 9.2f), V3(0, 2.0f, 0.9f), V3(0, 0, 1), V3(1, 0, 0), 2.2f, 1.2f, 1.0f, 0.16f, 0.1f);
  b.panel(V3(0, 1.1f, 8.4f), V3(1.6f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 1.3f, 1.0f, 0.1f, 0.12f, 0.08f);
  auto mk = b.mark();
  b.panel(V3(0, 1.1f, 8.4f), V3(1.6f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 1.3f, 1.0f, 0.1f, 0.12f, 0.08f);
  b.mirror(mk);
  b.color(V3(0.1f, 0.1f, 0.1f), 0.5f);
  mk = b.mark();
  b.cyl(V3(0.75f, 1.45f, -0.4f), V3(0.75f, 1.45f, 2.4f), 0.35f, 0.3f, 10, true, true);
  b.mirror(mk);
  wheel(b, V3(1.4f, -1.2f, 0.4f), 0.32f, 0.2f); wheel(b, V3(-1.4f, -1.2f, 0.4f), 0.32f, 0.2f);
  b.color(V3(0.2f, 0.2f, 0.2f), 0.3f);
  b.cyl(V3(1.3f, -0.6f, 0.4f), V3(1.4f, -1.2f, 0.4f), 0.07f, 0.07f, 6, false, false);
  b.cyl(V3(-1.3f, -0.6f, 0.4f), V3(-1.4f, -1.2f, 0.4f), 0.07f, 0.07f, 6, false, false);
  b.cyl(V3(0, 0.3f, 8.4f), V3(0, -0.85f, 9.0f), 0.06f, 0.06f, 6, false, false);
  wheel(b, V3(0, -0.9f, 9.0f), 0.2f, 0.12f);
  b.color(V3(0.12f, 0.12f, 0.13f), 0.4f);
  b.cyl(V3(0, 1.4f, -0.2f), V3(0, 2.75f, -0.2f), 0.14f, 0.1f, 8, true, true);
  b.cyl(V3(0, 2.7f, -0.2f), V3(0, 3.0f, -0.2f), 0.3f, 0.3f, 8, true, true);
  M.body = b;
  part(M, b, R_BODY);
  MB cn; cn.color(GLASS, 1.0f);
  cn.loft({{-5.0f, 0, 0.55f, 0.05f, 0.05f, 2}, {-4.6f, 0, 0.7f, 0.65f, 0.4f, 2.4f}, {-3.8f, 0, 0.95f, 0.95f, 0.5f, 3}, {-2.6f, 0, 1.15f, 1.05f, 0.4f, 3}, {-2.2f, 0, 1.1f, 0.4f, 0.2f, 2}}, 12, false, false);
  part(M, cn, R_CANOPY);
  MB rot; rot.color(V3(0.07f, 0.07f, 0.08f), 0.25f);
  for (int k = 0; k < 4; k++) { float a = k * PI * 0.5f; rot.boxRot(V3(cosf(a) * 4.2f, 3.0f, sinf(a) * 4.2f), V3(7.6f, 0.05f, 0.52f), qaxis(V3(0, 1, 0), -a)); }
  part(M, rot, R_ROTOR, V3(0, 3.0f, -0.2f));
  MB blur; blur.color(V3(0.1f, 0.1f, 0.11f), 0);
  blur.cyl(V3(0, 3.0f, -0.2f), V3(0, 3.01f, -0.2f), 8.0f, 8.0f, 22, true, true);
  part(M, blur, R_BLUR, V3(0, 3.0f, -0.2f));
  MB tr; tr.color(V3(0.1f, 0.1f, 0.1f), 0.3f);
  tr.box(V3(-0.3f, 2.4f, 10.0f), V3(0.03f, 2.2f, 0.28f)); tr.box(V3(-0.3f, 2.4f, 10.0f), V3(0.03f, 0.28f, 2.2f));
  part(M, tr, R_TAILROTOR, V3(-0.3f, 2.4f, 10.0f), V3(1, 0, 0));
  M.gearPts = {V3(0, -1.2f, 9.0f), V3(-1.4f, -1.52f, 0.4f), V3(1.4f, -1.52f, 0.4f)};
  M.muzzle = V3(1.1f, 0.6f, -2.0f);
  M.hp = {};
  cockpitHeli(M, V3(0.45f, 1.0f, -3.5f), 0.7f);
}

// =============================================================== C-130 style transport
static void buildC130(Model& M) {
  M.name = "C-130 Hercules"; M.length = 29.8f; M.span = 40.4f; M.radius = 24;
  V3 T(0.28f, 0.30f, 0.25f), B(0.44f, 0.46f, 0.44f);
  MB b; b.shaded(T, B, 0.3f);
  b.loft({{-14.9f, 0, -0.2f, 0.03f, 0.03f, 2}, {-14.0f, 0, -0.1f, 0.9f, 0.9f, 2.3f}, {-11.0f, 0, 0.1f, 1.45f, 1.55f, 2.3f}, {-6.0f, 0, 0.25f, 1.7f, 1.8f, 2.3f}, {4.0f, 0, 0.25f, 1.7f, 1.8f, 2.3f},
          {9.0f, 0, 0.5f, 1.5f, 1.6f, 2.3f}, {13.0f, 0, 1.2f, 0.9f, 1.1f, 2.2f}, {14.9f, 0, 1.6f, 0.5f, 0.8f, 2.1f}}, 16);
  auto mk = b.mark();
  b.panel(V3(1.5f, 1.55f, -2.0f), V3(18.7f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 5.2f, 2.9f, 0.5f, 0.8f, 0.35f, 0, 1, 0, 1, 3);
  for (int e = 0; e < 2; e++) {
    float x = e == 0 ? 5.0f : 10.0f;
    b.shaded(T * 0.95f, B, 0.3f);
    b.cyl(V3(x, 0.9f, -4.0f), V3(x, 0.9f, 0.6f), 0.55f, 0.6f, 10, true, false);
    b.cyl(V3(x, 0.9f, 0.6f), V3(x, 0.9f, 2.8f), 0.6f, 0.3f, 10, false, true);
  }
  b.mirror(mk);
  b.shaded(T, B, 0.3f);
  b.panel(V3(0, 1.5f, 9.0f), V3(0, 5.2f, 0), V3(0, 0, 1), V3(1, 0, 0), 6.6f, 3.0f, 3.3f, 0.5f, 0.25f, 0, 1, 0, 0.7f, 2);
  mk = b.mark();
  b.panel(V3(0, 6.7f, 11.8f), V3(6.8f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 3.4f, 2.0f, 1.0f, 0.3f, 0.18f, 0, 1, 0, 0.75f, 2);
  b.mirror(mk);
  M.body = b;
  part(M, b, R_BODY);
  MB cn; cn.color(GLASS, 1.0f);
  cn.loft({{-13.6f, 0, 1.1f, 0.5f, 0.3f, 2}, {-12.6f, 0, 1.3f, 1.0f, 0.55f, 2.3f}, {-11.2f, 0, 1.5f, 1.2f, 0.5f, 2.3f}, {-10.6f, 0, 1.3f, 0.9f, 0.3f, 2}}, 10, false, false);
  part(M, cn, R_CANOPY);
  float px[4] = {-5.0f, 5.0f, -10.0f, 10.0f};
  for (int i = 0; i < 4; i++) {
    MB pr; pr.color(V3(0.07f, 0.07f, 0.07f), 0.3f);
    for (int k = 0; k < 4; k++) { float a = k * PI * 0.5f; pr.boxRot(V3(px[i], 0.9f, -4.1f) + V3(cosf(a) * 1.7f, sinf(a) * 1.7f, 0), V3(3.3f, 0.22f, 0.04f), qaxis(V3(0, 0, 1), a)); }
    part(M, pr, R_PROP, V3(px[i], 0.9f, -4.1f));
    MB bl; bl.color(V3(0.1f, 0.1f, 0.1f), 0);
    bl.cyl(V3(px[i], 0.9f, -4.12f), V3(px[i], 0.9f, -4.14f), 1.8f, 1.8f, 16, true, true);
    part(M, bl, R_BLUR, V3(px[i], 0.9f, -4.13f));
  }
  M.gearPts = {V3(0, -2.2f, -8.0f), V3(-2.2f, -2.2f, 2.0f), V3(2.2f, -2.2f, 2.0f)};
}

// =============================================================== X-77 Nova: experimental energy jet
static void buildNova(Model& M) {
  M.name = "X-77 Nova"; M.length = 17.6f; M.span = 14.0f; M.radius = 11;
  V3 T(0.035f, 0.040f, 0.055f), B(0.08f, 0.09f, 0.12f), GLOW(0.03f, 0.62f, 1.0f);
  auto skin = [&](MB& m) { m.shaded(T, B, 0.40f); };
  auto strip = [&](MB& m, V3 a, V3 b, float r) { m.color(GLOW, 0.f, 3.4f); m.cyl(a, b, r * 1.5f, r * 1.5f, 6, true, true); };
  MB b; skin(b);
  // flat, sharp-edged body
  b.loft({{-9.2f, 0, -0.05f, 0.02f, 0.02f, 1.5f}, {-8.2f, 0, -0.03f, 0.32f, 0.16f, 1.5f}, {-6.5f, 0, 0, 0.78f, 0.38f, 1.5f}, {-4.5f, 0, 0.05f, 1.20f, 0.62f, 1.6f}, {-2.0f, 0, 0.05f, 1.65f, 0.72f, 1.7f},
          {1.0f, 0, 0.03f, 1.95f, 0.70f, 1.8f}, {4.0f, 0, 0, 1.95f, 0.62f, 2.2f}, {6.5f, 0, 0, 1.75f, 0.52f, 3.0f}, {7.6f, 0, 0, 1.6f, 0.46f, 3.5f}}, 20);
  auto mk = b.mark();
  b.panel(V3(0.9f, -0.05f, -5.2f), V3(3.0f, 0, 0), V3(0, 0, 1), V3(0, 1, 0), 10.6f, 5.4f, 5.4f, 0.42f, 0.22f, 0, 1, 0, 1, 3);        // long inner wing
  b.panel(V3(3.9f, -0.05f, 0.2f), V3(3.1f, -0.55f, 0), V3(0, 0, 1), V3(0.17f, 0.98f, 0), 5.4f, 1.5f, 5.2f, 0.22f, 0.07f, 0, 1, 0, 0.76f, 2);   // drooped outer wing
  b.panel(V3(1.5f, 0.35f, 3.4f), V3(1.75f, 2.0f, 0), V3(0, 0, 1), V3(0.75f, -0.66f, 0), 4.2f, 1.5f, 3.4f, 0.18f, 0.07f, 0, 1, 0, 0.72f, 2);    // canted fin
  // intakes under the wing roots
  b.box(V3(1.45f, -0.45f, -1.4f), V3(0.95f, 0.55f, 4.2f));
  b.color(V3(0.02f, 0.05f, 0.07f), 0.2f);
  b.box(V3(1.45f, -0.45f, -3.52f), V3(0.80f, 0.42f, 0.05f));
  strip(b, V3(1.05f, -0.68f, -3.54f), V3(1.85f, -0.68f, -3.54f), 0.025f);
  // light lines: wing edge, wing panel, spine, fin
  strip(b, V3(1.30f, 0.06f, -4.45f), V3(3.86f, 0.02f, 0.10f), 0.035f);
  strip(b, V3(3.95f, -0.03f, 0.26f), V3(6.90f, -0.58f, 5.22f), 0.03f);
  strip(b, V3(2.6f, 0.17f, 1.2f), V3(3.6f, 0.12f, 3.4f), 0.03f);
  strip(b, V3(0.42f, 0.66f, 0.2f), V3(0.55f, 0.58f, 5.6f), 0.03f);
  strip(b, V3(1.62f, 0.52f, 3.62f), V3(3.20f, 2.30f, 6.70f), 0.028f);
  // flat nozzles with a glowing core
  b.color(V3(0.05f, 0.05f, 0.06f), 0.6f);
  b.box(V3(0.85f, 0.42f, 7.9f), V3(1.35f, 0.10f, 1.3f)); b.box(V3(0.85f, -0.42f, 7.9f), V3(1.35f, 0.10f, 1.3f));
  b.box(V3(0.22f, 0, 7.9f), V3(0.09f, 0.86f, 1.3f)); b.box(V3(1.50f, 0, 7.9f), V3(0.09f, 0.86f, 1.3f));
  b.color(V3(0.25f, 0.85f, 1.0f), 0, 3.4f);
  b.box(V3(0.85f, 0, 8.0f), V3(1.16f, 0.66f, 0.06f));
  b.mirror(mk);
  // laser emitter under the nose
  b.color(V3(0.04f, 0.04f, 0.05f), 0.7f); b.cyl(V3(0, -0.42f, -5.6f), V3(0, -0.36f, -7.3f), 0.20f, 0.14f, 10, true, true);
  b.color(V3(1.0f, 0.25f, 0.45f), 0, 3.0f); b.cyl(V3(0, -0.36f, -7.3f), V3(0, -0.36f, -7.36f), 0.10f, 0.10f, 10, true, true);
  M.body = b; part(M, b, R_BODY);
  MB cn; cn.color(V3(0.02f, 0.07f, 0.10f), 1.0f);
  cn.loft({{-6.9f, 0, 0.30f, 0.05f, 0.04f, 2}, {-6.2f, 0, 0.42f, 0.32f, 0.22f, 2}, {-5.0f, 0, 0.58f, 0.52f, 0.42f, 2}, {-3.6f, 0, 0.64f, 0.54f, 0.42f, 2}, {-2.2f, 0, 0.62f, 0.34f, 0.26f, 2}, {-1.2f, 0, 0.62f, 0.06f, 0.06f, 2}}, 14, false, false);
  part(M, cn, R_CANOPY);
  MB ar; skin(ar);
  ar.panel(V3(3.9f, -0.05f, 0.2f), V3(3.1f, -0.55f, 0), V3(0, 0, 1), V3(0.17f, 0.98f, 0), 5.4f, 1.5f, 5.2f, 0.22f, 0.07f, 0.03f, 0.97f, 0.76f, 1, 1);
  V3 ap(5.4f, -0.3f, 5.6f);
  part(M, ar, R_AIL_R, ap); part(M, ar.mirroredCopy(), R_AIL_L, V3(-ap.x, ap.y, ap.z));
  // small foreplanes ahead of the wing: they move opposite to a tailplane
  MB st; skin(st);
  st.panel(V3(0.75f, 0.18f, -5.9f), V3(1.7f, 0.12f, 0), V3(0, 0, 1), V3(0, 1, 0), 1.6f, 0.6f, 1.5f, 0.09f, 0.04f, 0, 1, 0, 1, 1);
  strip(st, V3(0.85f, 0.20f, -5.80f), V3(2.42f, 0.30f, -4.42f), 0.022f);
  part(M, st, R_ELEV_R, V3(0.9f, 0.18f, -5.0f), V3(0, 1, 0), -0.8f); part(M, st.mirroredCopy(), R_ELEV_L, V3(-0.9f, 0.18f, -5.0f), V3(0, 1, 0), -0.8f);
  MB rd; skin(rd);
  rd.panel(V3(1.5f, 0.35f, 3.4f), V3(1.75f, 2.0f, 0), V3(0, 0, 1), V3(0.75f, -0.66f, 0), 4.2f, 1.5f, 3.4f, 0.18f, 0.07f, 0.08f, 1, 0.72f, 1, 1);
  part(M, rd, R_RUD_R, V3(2.3f, 1.3f, 7.2f)); part(M, rd.mirroredCopy(), R_RUD_L, V3(-2.3f, 1.3f, 7.2f));
  MB ng; strut(ng, V3(0, -0.4f, -4.9f), V3(0, -1.72f, -4.9f), 0.05f); wheel(ng, V3(0, -1.7f, -4.9f), 0.24f, 0.16f);
  part(M, ng, R_GEAR_NOSE, V3(0, -0.4f, -4.9f));
  MB mg; strut(mg, V3(1.7f, -0.4f, 1.6f), V3(1.7f, -1.6f, 1.6f), 0.07f); wheel(mg, V3(1.7f, -1.6f, 1.6f), 0.34f, 0.22f);
  part(M, mg, R_GEAR_R, V3(1.7f, -0.4f, 1.6f)); part(M, mg.mirroredCopy(), R_GEAR_L, V3(-1.7f, -0.4f, 1.6f));
  MB fl;
  fl.color(V3(0.65f, 0.95f, 1.0f), 0, 2.4f); fl.cyl(V3(0, 0, 0), V3(0, 0, 1.6f), 0.40f, 0.36f, 10, false, false);
  fl.color(V3(0.15f, 0.60f, 1.0f), 0, 2.4f); fl.cyl(V3(0, 0, 1.6f), V3(0, 0, 4.2f), 0.36f, 0.22f, 10, false, false);
  fl.color(V3(0.10f, 0.22f, 0.9f), 0, 1.8f); fl.cyl(V3(0, 0, 4.2f), V3(0, 0, 6.4f), 0.22f, 0.f, 10, false, false);
  M.exhaust = {V3(0.85f, 0, 8.4f), V3(-0.85f, 0, 8.4f)};
  for (V3 e : M.exhaust) part(M, fl, R_FLAME, e);
  M.gearPts = {V3(0, -1.95f, -4.9f), V3(-1.7f, -1.95f, 1.6f), V3(1.7f, -1.95f, 1.6f)};
  M.muzzle = V3(0, -0.36f, -7.5f);
  cockpitJet(M, V3(0, 0.98f, -4.2f), 0.45f);
}

// =============================================================== attack drones: a dark arrowhead with one red eye; the heavy one carries missile pods
static void buildDrone(Model& M, bool heavy) {
  float s = heavy ? 1.45f : 1.f;
  M.name = heavy ? "Hunter drone" : "Attack drone"; M.length = 7.4f * s; M.span = 8.4f * s; M.radius = 5 * s;
  V3 T(0.055f, 0.050f, 0.052f), B(0.12f, 0.11f, 0.11f), GLOW(1.0f, 0.025f, 0.015f);
  auto v = [&](float x, float y, float z) { return V3(x, y, z) * s; };
  auto strip = [&](MB& m, V3 a, V3 b, float r) { m.color(GLOW, 0.f, 3.2f); m.cyl(a, b, r * s, r * s, 6, true, true); };
  MB b; b.shaded(T, B, 0.45f);
  b.loft({{-3.8f * s, 0, 0, 0.10f * s, 0.06f * s, 1.6f}, {-2.6f * s, 0, 0.02f * s, 0.50f * s, 0.30f * s, 1.6f}, {-0.8f * s, 0, 0.05f * s, 0.85f * s, 0.48f * s, 1.7f},
          {1.4f * s, 0, 0.03f * s, 0.80f * s, 0.42f * s, 1.9f}, {2.9f * s, 0, 0, 0.55f * s, 0.32f * s, 2.4f}}, 16);
  auto mk = b.mark();
  b.panel(v(0.55f, 0, -1.8f), v(3.65f, -0.30f, 0), V3(0, 0, 1), V3(0.08f, 1, 0), 4.4f * s, 1.3f * s, 3.6f * s, 0.24f * s, 0.06f * s, 0, 1, 0, 1, 2);
  b.panel(v(4.15f, -0.30f, 1.9f), v(0.45f, 1.05f, 0), V3(0, 0, 1), V3(0.92f, -0.39f, 0), 1.25f * s, 0.6f * s, 0.7f * s, 0.07f * s, 0.04f * s, 0, 1, 0, 1, 1);
  strip(b, v(0.75f, 0.06f, -1.62f), v(4.10f, -0.24f, 1.76f), 0.035f);
  strip(b, v(0.30f, 0.46f, -0.6f), v(0.34f, 0.40f, 2.1f), 0.03f);
  if (heavy) {
    b.color(V3(0.07f, 0.065f, 0.065f), 0.5f); b.cyl(v(1.9f, -0.42f, -1.0f), v(1.9f, -0.42f, 1.9f), 0.27f * s, 0.27f * s, 10, true, true);
    b.color(GLOW, 0, 2.4f); b.cyl(v(1.9f, -0.42f, -1.0f), v(1.9f, -0.42f, -1.04f), 0.16f * s, 0.16f * s, 10, true, true);
  }
  b.mirror(mk);
  b.color(V3(0.03f, 0.03f, 0.03f), 0.8f); b.ellipsoid(v(0, 0.02f, -2.75f), v(0.42f, 0.30f, 0.55f), 12, 8);
  b.color(V3(1.0f, 0.12f, 0.05f), 0, 4.0f); b.ellipsoid(v(0, 0.05f, -3.18f), v(0.17f, 0.17f, 0.17f), 10, 8);
  b.color(V3(0.05f, 0.05f, 0.05f), 0.6f); b.cyl(v(0, 0, 2.8f), v(0, 0, 3.4f), 0.40f * s, 0.34f * s, 12, false, false);
  b.color(V3(1.0f, 0.35f, 0.10f), 0, 3.0f); b.cyl(v(0, 0, 3.0f), v(0, 0, 3.05f), 0.33f * s, 0.33f * s, 12, true, true);
  M.body = b; part(M, b, R_BODY);
  M.exhaust = {v(0, 0, 3.3f)};
  part(M, flameMB(0.27f * s, 2.6f * s), R_FLAME, M.exhaust[0]);
  M.gearPts = {v(0, -0.6f, -2), v(-1, -0.6f, 1), v(1, -0.6f, 1)};
  M.muzzle = v(0, -0.25f, -3.9f);
}

void buildAircraftModels() {
  buildDrone(gModels[M_DRONE], false);
  buildDrone(gModels[M_DRONE2], true);
  buildNova(gModels[M_NOVA]);
  buildF16(gModels[M_F16]);
  buildF22(gModels[M_F22]);
  buildA10(gModels[M_A10]);
  buildAttackHeli(gModels[M_AH64], false);
  buildUH60(gModels[M_UH60]);
  buildC130(gModels[M_C130]);
  buildFlanker(gModels[M_FLANKER]);
  buildAttackHeli(gModels[M_MI28], true);
}
