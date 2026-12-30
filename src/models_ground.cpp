// Ground vehicles, structures, weapons, runway builders
#include "models.h"

static Mesh up(const MB& mb) { Mesh m; m.upload(mb.v, mb.idx); return m; }
static void part(Model& M, const MB& mb, Role r, V3 pivot = V3(), V3 axis = V3(0, 1, 0), float gain = 1) {
  Part p; p.mesh = up(mb); p.role = r; p.pivot = pivot; p.axis = axis; p.gain = gain;
  M.parts.push_back(p);
}
static const V3 DARKG(0.07f, 0.07f, 0.075f);

static void wheelZ(MB& m, V3 c, float r, float wd) {
  m.color(V3(0.04f, 0.04f, 0.045f), 0.1f);
  m.cyl(c - V3(wd * 0.5f, 0, 0), c + V3(wd * 0.5f, 0, 0), r, r, 10, true, true);
}

// ---------------------------------------------------------------- vehicles
static void buildTank(Model& M) {
  M.name = "Main Battle Tank"; M.radius = 6; M.length = 8; M.span = 3.6f;
  V3 O(0.26f, 0.28f, 0.20f);
  MB b; b.color(O, 0.15f);
  b.box(V3(0, 0.95f, 0.0f), V3(3.0f, 0.85f, 6.2f));
  b.boxRot(V3(0, 1.0f, -3.35f), V3(3.0f, 0.12f, 1.6f), qaxis(V3(1, 0, 0), 0.42f));   // glacis
  b.box(V3(0, 1.45f, 2.4f), V3(2.8f, 0.25f, 1.4f));
  b.color(DARKG, 0.1f);
  for (int s = -1; s <= 1; s += 2) {
    b.box(V3(s * 1.7f, 0.65f, 0.0f), V3(0.75f, 0.9f, 7.2f));
    b.color(O * 0.8f, 0.1f);
    b.box(V3(s * 1.7f, 1.1f, 0.0f), V3(0.9f, 0.14f, 7.0f));
    b.color(DARKG, 0.1f);
    for (int i = 0; i < 6; i++) wheelZ(b, V3(s * 1.7f, 0.5f, -2.8f + i * 1.1f), 0.42f, 0.8f);
  }
  M.body = b;
  part(M, b, R_BODY);
  MB t; t.color(O * 1.05f, 0.2f);
  t.loft({{-2.1f, 0, 1.7f, 0.3f, 0.25f, 2.4f}, {-1.4f, 0, 1.85f, 1.1f, 0.5f, 2.6f}, {0.0f, 0, 1.9f, 1.4f, 0.55f, 2.6f}, {1.6f, 0, 1.85f, 1.35f, 0.5f, 2.6f}, {2.2f, 0, 1.8f, 0.9f, 0.4f, 2.4f}}, 12);
  t.color(DARKG, 0.2f);
  t.cyl(V3(0.7f, 2.45f, 0.4f), V3(0.7f, 2.55f, 0.4f), 0.3f, 0.3f, 8, true, true);
  part(M, t, R_TURRET, V3(0, 1.9f, 0.0f));
  MB g; g.color(O * 0.85f, 0.3f);
  g.cyl(V3(0, 1.85f, -1.6f), V3(0, 1.85f, -5.6f), 0.11f, 0.09f, 8, false, true);
  g.cyl(V3(0, 1.85f, -4.0f), V3(0, 1.85f, -4.6f), 0.16f, 0.16f, 8, true, true);
  part(M, g, R_GUNBARREL, V3(0, 1.85f, -1.6f));
  M.muzzle = V3(0, 1.85f, -5.6f);
  M.gearPts = {};
}
static void buildTruck(Model& M) {
  M.name = "Supply Truck"; M.radius = 5; M.length = 8; M.span = 2.6f;
  V3 O(0.30f, 0.30f, 0.22f);
  MB b; b.color(O, 0.15f);
  b.box(V3(0, 0.85f, 0), V3(2.2f, 0.3f, 7.2f));
  b.box(V3(0, 1.75f, -2.6f), V3(2.4f, 1.6f, 2.0f));
  b.color(V3(0.04f, 0.06f, 0.08f), 0.9f);
  b.box(V3(0, 2.1f, -3.62f), V3(2.1f, 0.7f, 0.05f));
  b.color(O * 0.85f, 0.1f);
  b.box(V3(0, 2.2f, 1.2f), V3(2.4f, 1.9f, 4.2f));
  b.color(V3(0.5f, 0.5f, 0.45f), 0.1f);
  b.boxRot(V3(0, 3.2f, 1.2f), V3(2.45f, 0.1f, 4.3f), Q());
  for (int a = 0; a < 3; a++) for (int s = -1; s <= 1; s += 2) wheelZ(b, V3(s * 1.1f, 0.62f, -2.6f + a * 2.6f), 0.62f, 0.4f);
  M.body = b;
  part(M, b, R_BODY);
}
static void buildAPC(Model& M) {
  M.name = "APC"; M.radius = 5; M.length = 7; M.span = 3;
  V3 O(0.27f, 0.29f, 0.22f);
  MB b; b.color(O, 0.15f);
  b.loft({{-3.4f, 0, 1.0f, 0.4f, 0.3f, 3}, {-2.4f, 0, 1.15f, 1.35f, 0.55f, 3.2f}, {0, 0, 1.3f, 1.5f, 0.75f, 3.4f}, {2.8f, 0, 1.3f, 1.5f, 0.7f, 3.4f}, {3.4f, 0, 1.25f, 1.4f, 0.6f, 3.2f}}, 10);
  b.color(DARKG, 0.1f);
  for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 4; i++) wheelZ(b, V3(s * 1.5f, 0.6f, -2.3f + i * 1.6f), 0.6f, 0.45f);
  M.body = b;
  part(M, b, R_BODY);
  MB t; t.color(O * 1.05f, 0.2f);
  t.loft({{-0.9f, 0, 2.2f, 0.4f, 0.25f, 2.4f}, {-0.4f, 0, 2.3f, 0.75f, 0.35f, 2.4f}, {0.8f, 0, 2.3f, 0.75f, 0.35f, 2.4f}, {1.2f, 0, 2.2f, 0.4f, 0.25f, 2.4f}}, 10);
  part(M, t, R_TURRET, V3(0, 2.3f, 0));
  MB g; g.color(DARKG, 0.3f);
  g.cyl(V3(0, 2.35f, -0.8f), V3(0, 2.35f, -2.4f), 0.05f, 0.05f, 6, false, true);
  part(M, g, R_GUNBARREL, V3(0, 2.35f, -0.8f));
  M.muzzle = V3(0, 2.35f, -2.4f);
}
static void buildSAM(Model& M) {
  M.name = "SAM Launcher"; M.radius = 8; M.length = 11; M.span = 3.2f;
  V3 O(0.28f, 0.30f, 0.22f);
  MB b; b.color(O, 0.15f);
  b.box(V3(0, 1.0f, 0), V3(2.7f, 0.5f, 10.0f));
  b.box(V3(0, 2.1f, -3.8f), V3(2.7f, 1.8f, 2.4f));
  b.color(V3(0.04f, 0.06f, 0.08f), 0.9f);
  b.box(V3(0, 2.5f, -5.02f), V3(2.3f, 0.7f, 0.05f));
  b.color(O * 0.9f, 0.1f);
  b.box(V3(0, 1.55f, 1.2f), V3(2.2f, 0.4f, 5.0f));
  for (int a = 0; a < 4; a++) for (int s = -1; s <= 1; s += 2) wheelZ(b, V3(s * 1.2f, 0.75f, -3.7f + a * 2.5f), 0.75f, 0.5f);
  M.body = b;
  part(M, b, R_BODY);
  MB l; l.color(V3(0.55f, 0.57f, 0.5f), 0.3f);
  for (int i = 0; i < 4; i++) {
    float x = (i % 2 ? 0.55f : -0.55f), y = 2.35f + (i / 2) * 0.95f;
    l.cyl(V3(x, y, 4.0f), V3(x, y, -3.0f), 0.36f, 0.36f, 10, true, true);
    l.color(V3(0.8f, 0.8f, 0.78f), 0.3f);
    l.cyl(V3(x, y, -2.9f), V3(x, y, -4.0f), 0.3f, 0.05f, 8, false, true);
    l.color(V3(0.55f, 0.57f, 0.5f), 0.3f);
  }
  part(M, l, R_LAUNCHER, V3(0, 2.7f, 2.5f));
}
static void buildRadarTruck(Model& M) {
  M.name = "Radar Vehicle"; M.radius = 7; M.length = 10; M.span = 3;
  V3 O(0.29f, 0.30f, 0.23f);
  MB b; b.color(O, 0.15f);
  b.box(V3(0, 1.0f, 0), V3(2.6f, 0.5f, 9.0f));
  b.box(V3(0, 2.0f, -3.4f), V3(2.6f, 1.7f, 2.2f));
  b.box(V3(0, 2.4f, 1.8f), V3(2.7f, 2.6f, 4.6f));
  b.color(V3(0.04f, 0.06f, 0.08f), 0.9f);
  b.box(V3(0, 2.4f, -4.52f), V3(2.2f, 0.7f, 0.05f));
  b.color(DARKG, 0.2f);
  for (int a = 0; a < 3; a++) for (int s = -1; s <= 1; s += 2) wheelZ(b, V3(s * 1.2f, 0.7f, -3.4f + a * 3.0f), 0.7f, 0.5f);
  b.color(V3(0.3f, 0.3f, 0.3f), 0.5f);
  b.cyl(V3(0, 3.7f, 1.8f), V3(0, 4.4f, 1.8f), 0.18f, 0.18f, 8, true, true);
  M.body = b;
  part(M, b, R_BODY);
  MB d; d.color(V3(0.62f, 0.64f, 0.62f), 0.4f);
  d.cyl(V3(0, 4.4f, 1.8f), V3(0, 4.55f, 1.8f), 0.8f, 0.8f, 10, true, true);
  d.boxRot(V3(0, 5.3f, 1.8f), V3(4.2f, 1.7f, 0.12f), qaxis(V3(1, 0, 0), 0.0f));
  d.color(DARKG, 0.3f);
  d.box(V3(0, 5.3f, 1.65f), V3(0.2f, 0.2f, 0.4f));
  part(M, d, R_DISH, V3(0, 4.4f, 1.8f));
}
static void buildAAA(Model& M) {
  M.name = "AA Gun"; M.radius = 5; M.length = 7; M.span = 3.2f;
  V3 O(0.27f, 0.29f, 0.21f);
  MB b; b.color(O, 0.15f);
  b.box(V3(0, 0.95f, 0), V3(2.6f, 0.9f, 6.0f));
  b.boxRot(V3(0, 1.0f, -3.1f), V3(2.6f, 0.1f, 1.4f), qaxis(V3(1, 0, 0), 0.4f));
  b.color(DARKG, 0.1f);
  for (int s = -1; s <= 1; s += 2) { b.box(V3(s * 1.5f, 0.6f, 0), V3(0.7f, 0.85f, 6.4f)); for (int i = 0; i < 5; i++) wheelZ(b, V3(s * 1.5f, 0.45f, -2.4f + i * 1.2f), 0.4f, 0.75f); }
  M.body = b;
  part(M, b, R_BODY);
  MB t; t.color(O * 1.05f, 0.2f);
  t.box(V3(0, 2.2f, 0.4f), V3(2.4f, 1.0f, 2.6f));
  t.color(V3(0.3f, 0.3f, 0.3f), 0.5f);
  t.cyl(V3(0.8f, 2.75f, 1.4f), V3(0.8f, 3.3f, 1.4f), 0.04f, 0.04f, 5, false, false);
  t.boxRot(V3(0.8f, 3.4f, 1.4f), V3(0.9f, 0.5f, 0.06f), Q());
  part(M, t, R_TURRET, V3(0, 1.7f, 0.4f));
  MB g; g.color(DARKG, 0.3f);
  for (int i = 0; i < 4; i++) { float x = (i % 2 ? 0.28f : -0.28f), y = 2.35f + (i / 2) * 0.35f; g.cyl(V3(x, y, -0.6f), V3(x, y, -3.0f), 0.055f, 0.045f, 6, false, true); }
  part(M, g, R_GUNBARREL, V3(0, 2.4f, -0.6f));
  M.muzzle = V3(0, 2.5f, -3.0f);
}
static void buildRadarStation(Model& M) {
  M.name = "Radar Station"; M.radius = 14; M.length = 12; M.span = 12;
  V3 C(0.55f, 0.55f, 0.52f);
  MB b; b.color(C, 0.1f);
  b.box(V3(0, 2.0f, 0), V3(8.0f, 4.0f, 6.0f));
  b.color(DARKG, 0.1f);
  b.box(V3(0, 1.4f, -3.02f), V3(2.0f, 2.6f, 0.06f));
  b.color(V3(0.5f, 0.5f, 0.5f), 0.4f);
  b.cyl(V3(0, 4.0f, 0), V3(0, 12.0f, 0), 0.6f, 0.45f, 8, true, true);
  b.color(C * 0.9f, 0.1f);
  b.box(V3(0, 12.4f, 0), V3(2.2f, 0.8f, 2.2f));
  b.color(V3(0.7f, 0.1f, 0.1f), 0.1f);
  b.box(V3(0, 4.3f, 0), V3(0.9f, 0.6f, 0.9f));
  M.body = b;
  part(M, b, R_BODY);
  MB d; d.color(V3(0.72f, 0.74f, 0.72f), 0.4f);
  d.boxRot(V3(0, 14.4f, 0), V3(9.0f, 3.4f, 0.25f), Q());
  d.cyl(V3(0, 12.8f, 0), V3(0, 13.4f, 0), 0.5f, 0.5f, 8, true, true);
  d.color(DARKG, 0.3f);
  d.box(V3(0, 14.4f, -0.5f), V3(0.3f, 0.3f, 0.9f));
  part(M, d, R_DISH, V3(0, 12.8f, 0));
}
static void buildHangar(Model& M) {
  M.name = "Hangar"; M.radius = 24; M.length = 40; M.span = 26;
  MB b; b.color(V3(0.48f, 0.48f, 0.45f), 0.1f);
  b.loft({{-18.0f, 0, 0, 12.0f, 6.8f, 2.2f}, {-17.9f, 0, 0, 12.0f, 6.8f, 2.2f}, {18.0f, 0, 0, 12.0f, 6.8f, 2.2f}, {18.1f, 0, 0, 12.0f, 6.8f, 2.2f}}, 20, true, true);
  b.color(V3(0.12f, 0.12f, 0.13f), 0.1f);
  b.box(V3(0, 2.6f, -18.15f), V3(16.0f, 5.2f, 0.3f));
  b.color(V3(0.3f, 0.3f, 0.28f), 0.1f);
  b.box(V3(0, 7.0f, 0), V3(0.8f, 0.5f, 36.0f));
  M.body = b;
  part(M, b, R_BODY);
}
static void buildTower(Model& M) {
  M.name = "Control Tower"; M.radius = 14; M.length = 8; M.span = 8;
  MB b; b.color(V3(0.62f, 0.62f, 0.6f), 0.1f);
  b.box(V3(0, 2.2f, 0), V3(9.0f, 4.4f, 7.0f));
  b.cyl(V3(0, 4.4f, 0), V3(0, 17.0f, 0), 1.6f, 1.3f, 10, true, true);
  b.color(V3(0.5f, 0.5f, 0.5f), 0.1f);
  b.cyl(V3(0, 17.0f, 0), V3(0, 18.0f, 0), 3.4f, 3.8f, 10, true, true);
  b.color(V3(0.05f, 0.1f, 0.14f), 1.0f);
  b.cyl(V3(0, 18.0f, 0), V3(0, 20.2f, 0), 3.8f, 3.4f, 10, false, false);
  b.color(V3(0.5f, 0.5f, 0.5f), 0.1f);
  b.cyl(V3(0, 20.2f, 0), V3(0, 20.7f, 0), 3.8f, 3.8f, 10, true, true);
  b.color(V3(0.4f, 0.4f, 0.4f), 0.4f);
  b.cyl(V3(0, 20.7f, 0), V3(0, 24.0f, 0), 0.08f, 0.04f, 5, false, false);
  b.color(V3(0.9f, 0.15f, 0.1f), 0.1f, 1.0f);
  b.box(V3(0, 24.1f, 0), V3(0.3f, 0.3f, 0.3f));
  M.body = b;
  part(M, b, R_BODY);
}
static void buildBunker(Model& M) {
  M.name = "Command Bunker"; M.radius = 14; M.length = 24; M.span = 16;
  MB b; b.color(V3(0.42f, 0.42f, 0.38f), 0.08f);
  b.loft({{-9.0f, 0, 0, 7.5f, 3.2f, 2.6f}, {-8.9f, 0, 0, 7.5f, 3.2f, 2.6f}, {9.0f, 0, 0, 7.5f, 3.2f, 2.6f}, {9.1f, 0, 0, 7.5f, 3.2f, 2.6f}}, 16, true, true);
  b.color(V3(0.05f, 0.05f, 0.05f), 0.1f);
  b.box(V3(0, 1.1f, -9.15f), V3(5.0f, 2.2f, 0.3f));
  b.color(V3(0.3f, 0.34f, 0.25f), 0.05f);
  b.box(V3(0, 3.2f, 1.0f), V3(7.0f, 0.3f, 14.0f));
  b.color(V3(0.5f, 0.5f, 0.5f), 0.3f);
  b.cyl(V3(3.0f, 3.2f, 4.0f), V3(3.0f, 9.0f, 4.0f), 0.1f, 0.05f, 5, false, false);
  M.body = b;
  part(M, b, R_BODY);
}
static void buildFuelTank(Model& M) {
  M.name = "Fuel Depot"; M.radius = 16; M.length = 28; M.span = 28;
  MB b;
  for (int i = 0; i < 3; i++) {
    float x = (i - 1) * 14.0f, z = (i % 2) * 3.0f;
    b.color(V3(0.82f, 0.82f, 0.8f), 0.15f);
    b.cyl(V3(x, 0, z), V3(x, 9.0f, z), 6.0f, 6.0f, 16, false, false);
    b.color(V3(0.72f, 0.72f, 0.7f), 0.2f);
    b.cyl(V3(x, 9.0f, z), V3(x, 10.4f, z), 6.0f, 3.8f, 16, true, true);
    b.color(V3(0.7f, 0.15f, 0.1f), 0.1f);
    b.cyl(V3(x, 6.2f, z), V3(x, 6.9f, z), 6.02f, 6.02f, 16, false, false);
  }
  b.color(V3(0.3f, 0.3f, 0.28f), 0.1f);
  b.cyl(V3(-14.0f, 0, 0), V3(14.0f, 0.2f, 0), 0.4f, 0.4f, 6, false, false);
  M.body = b;
  part(M, b, R_BODY);
}
static void gableBuilding(MB& b, V3 wall, V3 roof, float w, float h, float l, float rh) {
  b.color(wall, 0.08f);
  b.box(V3(0, h * 0.5f, 0), V3(w, h, l));
  b.color(roof, 0.12f);
  V3 a(-w * 0.55f, h, -l * 0.55f), c(w * 0.55f, h, -l * 0.55f), d(0, h + rh, -l * 0.55f), a2(-w * 0.55f, h, l * 0.55f), c2(w * 0.55f, h, l * 0.55f), d2(0, h + rh, l * 0.55f);
  b.quadN(a, d, d2, a2, norm(V3(-rh, w * 0.55f, 0)));
  b.quadN(c, d, d2, c2, norm(V3(rh, w * 0.55f, 0)));
  b.tri(a, c, d); b.tri(a2, d2, c2);
}
static void buildWarehouse(Model& M) {
  M.name = "Warehouse"; M.radius = 18; M.length = 30; M.span = 14;
  MB b; gableBuilding(b, V3(0.55f, 0.52f, 0.46f), V3(0.35f, 0.34f, 0.32f), 14, 5.5f, 28, 2.5f);
  b.color(DARKG, 0.1f); b.box(V3(0, 2.0f, -14.05f), V3(5, 4, 0.2f));
  M.body = b; part(M, b, R_BODY);
}
static void buildHouse(Model& M) {
  M.name = "Building"; M.radius = 7; M.length = 8; M.span = 6;
  MB b; gableBuilding(b, V3(0.62f, 0.58f, 0.5f), V3(0.42f, 0.2f, 0.14f), 6.0f, 3.6f, 8.0f, 1.8f);
  b.color(V3(0.1f, 0.12f, 0.14f), 0.7f);
  b.box(V3(0, 2.0f, -4.02f), V3(1.0f, 1.6f, 0.1f)); b.box(V3(3.02f, 2.2f, 0.5f), V3(0.1f, 1.0f, 1.2f)); b.box(V3(-3.02f, 2.2f, 0.5f), V3(0.1f, 1.0f, 1.2f));
  M.body = b; part(M, b, R_BODY);
}
static void buildTent(Model& M) {
  M.name = "Tent"; M.radius = 6; M.length = 8; M.span = 5;
  MB b; gableBuilding(b, V3(0.35f, 0.38f, 0.26f), V3(0.33f, 0.36f, 0.25f), 4.6f, 0.9f, 7.0f, 2.0f);
  M.body = b; part(M, b, R_BODY);
}
static void buildAntenna(Model& M) {
  M.name = "Comms Mast"; M.radius = 25; M.length = 4; M.span = 4;
  MB b; b.color(V3(0.75f, 0.75f, 0.74f), 0.3f);
  b.cyl(V3(0, 0, 0), V3(0, 45.0f, 0), 0.5f, 0.2f, 6, false, false);
  for (int i = 0; i < 5; i++) { float y = 8.0f + i * 7.5f; b.cyl(V3(-3.0f + i * 0.4f, y, 0), V3(3.0f - i * 0.4f, y, 0), 0.07f, 0.07f, 4, false, false); }
  b.color(V3(0.9f, 0.15f, 0.1f), 0.1f, 1.2f);
  b.box(V3(0, 45.4f, 0), V3(0.5f, 0.5f, 0.5f));
  b.color(V3(0.4f, 0.4f, 0.4f), 0.2f);
  b.box(V3(0, 1.2f, 0), V3(4, 2.4f, 4));
  M.body = b; part(M, b, R_BODY);
}
static void buildCrate(Model& M) {
  M.name = "Supply Cache"; M.radius = 6; M.length = 6; M.span = 6;
  MB b; b.color(V3(0.3f, 0.32f, 0.22f), 0.08f);
  b.box(V3(0, 0.6f, 0), V3(1.6f, 1.2f, 1.6f)); b.box(V3(1.8f, 0.5f, 0.4f), V3(1.4f, 1.0f, 1.4f)); b.box(V3(-1.6f, 0.45f, -0.6f), V3(1.3f, 0.9f, 1.3f)); b.box(V3(0.4f, 1.6f, 0.2f), V3(1.3f, 0.8f, 1.3f));
  M.body = b; part(M, b, R_BODY);
}
static void buildShip(Model& M) {
  M.name = "Patrol Ship"; M.radius = 40; M.length = 90; M.span = 14;
  MB b; b.color(V3(0.4f, 0.43f, 0.46f), 0.25f);
  b.loft({{-45.0f, 0, 2.0f, 0.2f, 2.5f, 2}, {-38.0f, 0, 2.0f, 3.0f, 4.0f, 2.4f}, {-20.0f, 0, 2.0f, 6.0f, 4.2f, 2.5f}, {10.0f, 0, 2.0f, 6.8f, 4.0f, 2.5f}, {32.0f, 0, 2.0f, 6.2f, 3.8f, 2.4f}, {44.0f, 0, 2.2f, 5.0f, 3.2f, 2.2f}}, 14, false, true);
  b.color(V3(0.5f, 0.52f, 0.54f), 0.25f);
  b.box(V3(0, 7.5f, 5.0f), V3(8.0f, 4.0f, 22.0f));
  b.box(V3(0, 11.5f, 2.0f), V3(5.5f, 3.5f, 9.0f));
  b.color(V3(0.04f, 0.07f, 0.1f), 0.9f);
  b.box(V3(0, 11.8f, -2.55f), V3(5.0f, 1.0f, 0.1f));
  b.color(V3(0.45f, 0.47f, 0.5f), 0.3f);
  b.cyl(V3(0, 13.0f, 2.0f), V3(0, 22.0f, 2.0f), 0.4f, 0.2f, 6, false, false);
  b.box(V3(0, 18.0f, 2.0f), V3(5.0f, 0.2f, 0.5f));
  b.color(V3(0.35f, 0.38f, 0.4f), 0.3f);
  b.cyl(V3(0, 5.6f, -22.0f), V3(0, 6.8f, -22.0f), 2.2f, 1.8f, 10, true, true);
  b.cyl(V3(0, 6.4f, -22.0f), V3(0, 6.4f, -29.0f), 0.2f, 0.16f, 6, false, true);
  b.color(V3(0.18f, 0.2f, 0.22f), 0.2f);
  b.box(V3(0, 5.0f, 24.0f), V3(5.0f, 0.2f, 10.0f));
  b.color(V3(0.5f, 0.1f, 0.1f), 0.1f);
  b.box(V3(0, 0.9f, 0), V3(13.0f, 0.5f, 88.0f));
  M.body = b; part(M, b, R_BODY);
  M.gearPts = {};
}
static void buildPilot(Model& M) {
  M.name = "Downed Pilot"; M.radius = 3; M.length = 2; M.span = 2;
  MB b; b.color(V3(0.9f, 0.4f, 0.05f), 0.1f);
  b.box(V3(0, 1.1f, 0), V3(0.5f, 0.6f, 0.3f));
  b.color(V3(0.25f, 0.28f, 0.2f), 0.1f);
  b.box(V3(-0.12f, 0.4f, 0), V3(0.2f, 0.8f, 0.22f)); b.box(V3(0.12f, 0.4f, 0), V3(0.2f, 0.8f, 0.22f));
  b.color(V3(0.8f, 0.7f, 0.6f), 0.2f);
  b.ellipsoid(V3(0, 1.62f, 0), V3(0.17f, 0.2f, 0.17f), 8, 5);
  b.color(V3(0.9f, 0.9f, 0.88f), 0.1f);
  b.box(V3(-0.4f, 1.3f, 0.0f), V3(0.12f, 0.1f, 0.9f)); b.box(V3(0.4f, 1.3f, 0.0f), V3(0.12f, 0.1f, 0.9f));  // arms up
  M.body = b; part(M, b, R_BODY);
}

// ---------------------------------------------------------------- weapons
static void missileMesh(MB& m, float L, float r, V3 col, V3 band, bool fins) {
  m.color(col, 0.5f);
  m.cyl(V3(0, 0, -L * 0.5f + r * 3.0f), V3(0, 0, L * 0.5f), r, r, 8, false, true);
  m.cyl(V3(0, 0, -L * 0.5f), V3(0, 0, -L * 0.5f + r * 3.0f), 0.03f, r, 8, false, false);
  m.color(band, 0.3f);
  m.cyl(V3(0, 0, -L * 0.2f), V3(0, 0, -L * 0.2f + r * 0.8f), r * 1.01f, r * 1.01f, 8, false, false);
  if (fins) {
    m.color(col * 0.85f, 0.4f);
    for (int i = 0; i < 4; i++) {
      float a = i * PI * 0.5f + PI * 0.25f;
      V3 d(cosf(a), sinf(a), 0);
      Q q = qlook(V3(0, 0, -1), d);
      m.boxRot(d * (r + r * 1.2f) + V3(0, 0, L * 0.5f - r * 2.0f), V3(0.02f, r * 2.4f, r * 4.0f), qbasis(V3(-d.y, d.x, 0) * -1.f, d, V3(0, 0, 1)));
      m.boxRot(d * (r + r * 0.9f) + V3(0, 0, -L * 0.18f), V3(0.02f, r * 1.8f, r * 2.4f), qbasis(V3(-d.y, d.x, 0) * -1.f, d, V3(0, 0, 1)));
      (void)q;
    }
  }
}
static void buildWeapons() {
  { Model& M = gModels[M_AIM9]; M.name = "AIM-9"; MB m; missileMesh(m, 2.9f, 0.065f, V3(0.85f, 0.85f, 0.82f), V3(0.9f, 0.7f, 0.1f), true); M.body = m; part(M, m, R_BODY); }
  { Model& M = gModels[M_AIM120]; M.name = "AIM-120"; MB m; missileMesh(m, 3.7f, 0.09f, V3(0.8f, 0.82f, 0.8f), V3(0.2f, 0.3f, 0.6f), true); M.body = m; part(M, m, R_BODY); }
  { Model& M = gModels[M_AGM]; M.name = "AGM-65"; MB m; missileMesh(m, 2.5f, 0.15f, V3(0.55f, 0.58f, 0.5f), V3(0.9f, 0.9f, 0.1f), true); M.body = m; part(M, m, R_BODY); }
  { Model& M = gModels[M_BOMB]; M.name = "Mk-82"; MB m;
    m.color(V3(0.3f, 0.32f, 0.26f), 0.4f);
    m.loft({{-1.1f, 0, 0, 0.02f, 0.02f, 2}, {-0.8f, 0, 0, 0.12f, 0.12f, 2}, {-0.2f, 0, 0, 0.16f, 0.16f, 2}, {0.5f, 0, 0, 0.14f, 0.14f, 2}, {1.0f, 0, 0, 0.07f, 0.07f, 2}, {1.1f, 0, 0, 0.07f, 0.07f, 2}}, 10, false, true);
    m.color(V3(0.9f, 0.8f, 0.1f), 0.2f); m.cyl(V3(0, 0, -0.3f), V3(0, 0, -0.1f), 0.162f, 0.162f, 10, false, false);
    m.color(V3(0.25f, 0.27f, 0.22f), 0.3f);
    for (int i = 0; i < 4; i++) { float a = i * PI * 0.5f + 0.78f; V3 d(cosf(a), sinf(a), 0); m.boxRot(d * 0.2f + V3(0, 0, 0.95f), V3(0.02f, 0.28f, 0.45f), qbasis(V3(-d.y, d.x, 0) * -1.f, d, V3(0, 0, 1))); }
    M.body = m; part(M, m, R_BODY); }
  { Model& M = gModels[M_ROCKETPOD]; M.name = "Rocket pod"; MB m; m.color(V3(0.3f, 0.32f, 0.25f), 0.3f);
    m.cyl(V3(0, 0, -0.9f), V3(0, 0, 0.9f), 0.28f, 0.28f, 10, true, true); m.color(DARKG, 0.2f); m.cyl(V3(0, 0, -0.92f), V3(0, 0, -0.9f), 0.24f, 0.24f, 10, true, true);
    M.body = m; part(M, m, R_BODY); }
  { Model& M = gModels[M_FLAREBALL]; M.name = "flare"; MB m; m.color(V3(1, 0.9f, 0.6f), 0, 3.f); m.ellipsoid(V3(0, 0, 0), V3(0.2f, 0.2f, 0.2f), 6, 4); M.body = m; part(M, m, R_BODY); }
}

void buildGroundModels() {
  buildTank(gModels[M_TANK]);
  buildTruck(gModels[M_TRUCK]);
  buildAPC(gModels[M_APC]);
  buildSAM(gModels[M_SAM]);
  buildRadarTruck(gModels[M_RADARTRUCK]);
  buildAAA(gModels[M_AAA]);
  buildRadarStation(gModels[M_RADARSTN]);
  buildHangar(gModels[M_HANGAR]);
  buildTower(gModels[M_TOWER]);
  buildBunker(gModels[M_BUNKER]);
  buildFuelTank(gModels[M_FUELTANK]);
  buildWarehouse(gModels[M_WAREHOUSE]);
  buildHouse(gModels[M_HOUSE]);
  buildTent(gModels[M_TENT]);
  buildAntenna(gModels[M_ANTENNA]);
  buildCrate(gModels[M_CRATE]);
  buildShip(gModels[M_SHIP]);
  buildPilot(gModels[M_PILOT]);
  buildWeapons();
}

// ---------------------------------------------------------------- runway & pads
MB buildRunway(float L, float W, bool lights) {
  MB m;
  const V3 up(0, 1, 0);
  float y = 0.14f, hl = L * 0.5f, hw = W * 0.5f;
  auto Q4 = [&](float x0, float x1, float z0, float z1, float yy) { m.quadN(V3(x0, yy, z0), V3(x1, yy, z0), V3(x1, yy, z1), V3(x0, yy, z1), up); };
  m.color(V3(0.28f, 0.28f, 0.28f), 0.05f);                               // shoulders
  Q4(-hw - 14, hw + 14, -hl - 25, hl + 25, y - 0.04f);
  m.color(V3(0.075f, 0.075f, 0.08f), 0.08f);                            // asphalt
  Q4(-hw, hw, -hl, hl, y);
  m.color(V3(0.85f, 0.85f, 0.8f), 0.05f);
  Q4(-hw + 0.6f, -hw + 1.1f, -hl + 2, hl - 2, y + 0.02f);               // edge lines
  Q4(hw - 1.1f, hw - 0.6f, -hl + 2, hl - 2, y + 0.02f);
  for (float z = -hl + 80; z < hl - 80; z += 50) Q4(-0.45f, 0.45f, z, z + 28, y + 0.02f);   // centerline dashes
  for (int end = -1; end <= 1; end += 2) {
    float z0 = end * (hl - 4);
    for (int i = -6; i <= 6; i++) if (i != 0) Q4(i * 2.3f - 0.7f, i * 2.3f + 0.7f, z0 - end * 0, z0 - end * 26 + (end < 0 ? 0 : 0), y + 0.02f);   // threshold bars
    for (int k = 1; k <= 3; k++) {                                       // touchdown zone marks
      float z = end * (hl - 4 - 150 * k);
      Q4(-5.0f, -3.8f, z, z - end * 22, y + 0.02f); Q4(3.8f, 5.0f, z, z - end * 22, y + 0.02f);
      Q4(-8.0f, -6.8f, z, z - end * 22, y + 0.02f); Q4(6.8f, 8.0f, z, z - end * 22, y + 0.02f);
    }
  }
  if (lights) {
    m.color(V3(1.0f, 0.92f, 0.7f), 0, 1.6f);
    for (float z = -hl; z <= hl; z += 60) { m.box(V3(-hw - 1.5f, 0.3f, z), V3(0.5f, 0.35f, 0.5f)); m.box(V3(hw + 1.5f, 0.3f, z), V3(0.5f, 0.35f, 0.5f)); }
    m.color(V3(0.1f, 1.0f, 0.3f), 0, 1.8f);
    for (int i = -4; i <= 4; i++) m.box(V3(i * 3.5f, 0.3f, -hl - 3), V3(0.5f, 0.35f, 0.5f));
    m.color(V3(1.0f, 0.12f, 0.1f), 0, 1.8f);
    for (int i = -4; i <= 4; i++) m.box(V3(i * 3.5f, 0.3f, hl + 3), V3(0.5f, 0.35f, 0.5f));
  }
  return m;
}
MB buildHelipad(float r) {
  MB m;
  m.color(V3(0.22f, 0.22f, 0.22f), 0.05f);
  m.cyl(V3(0, 0.1f, 0), V3(0, 0.16f, 0), r, r, 24, true, false);
  m.color(V3(0.9f, 0.9f, 0.85f), 0.05f);
  m.cyl(V3(0, 0.17f, 0), V3(0, 0.18f, 0), r * 0.92f, r * 0.92f, 24, false, false);
  m.color(V3(0.22f, 0.22f, 0.22f), 0.05f);
  m.cyl(V3(0, 0.17f, 0), V3(0, 0.185f, 0), r * 0.86f, r * 0.86f, 24, true, false);
  m.color(V3(0.9f, 0.9f, 0.85f), 0.05f);
  float s = r * 0.5f;
  m.box(V3(-s * 0.45f, 0.19f, 0), V3(r * 0.12f, 0.03f, s * 1.6f));
  m.box(V3(s * 0.45f, 0.19f, 0), V3(r * 0.12f, 0.03f, s * 1.6f));
  m.box(V3(0, 0.19f, 0), V3(s * 0.9f, 0.03f, r * 0.12f));
  return m;
}
