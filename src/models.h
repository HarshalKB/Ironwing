// Procedural 3D models: aircraft, helicopters, vehicles, structures, weapons
#pragma once
#include "gfx.h"
#include <vector>

// Mesh builder ---------------------------------------------------------
struct MB {
  std::vector<Vtx> v;
  std::vector<uint32_t> idx;
  V3 top{0.5f, 0.5f, 0.5f}, belly{0.5f, 0.5f, 0.5f};
  bool shade = false;
  float g = 0.25f, e = 0.f;
  struct Mark { size_t v, i; };

  void color(V3 c, float gloss = 0.25f, float emis = 0.f) { top = belly = c; shade = false; g = gloss; e = emis; }
  void shaded(V3 t, V3 b, float gloss = 0.3f) { top = t; belly = b; shade = true; g = gloss; e = 0; }
  uint32_t add(V3 p, V3 n);
  void tri(V3 a, V3 b, V3 c);                    // flat, winding defines normal
  void triN(V3 a, V3 b, V3 c, V3 na, V3 nb, V3 nc);  // smooth, auto-oriented to the normals
  void quadN(V3 a, V3 b, V3 c, V3 d, V3 n);      // flat quad oriented to normal n
  void box(V3 c, V3 size);
  void boxRot(V3 c, V3 size, Q q);
  void cyl(V3 a, V3 b, float r0, float r1, int seg = 10, bool capA = true, bool capB = true);
  void ellipsoid(V3 c, V3 r, int seg = 12, int rings = 8);
  struct Sec { float z, cx, cy, hw, hh, e; };
  void loft(const std::vector<Sec>& s, int seg = 14, bool capNose = true, bool capTail = true);
  // wing-like panel. spanDir: root->tip full span vector. chordDir: unit LE->TE. thickDir: unit up.
  void panel(V3 root, V3 spanVec, V3 chordDir, V3 thickDir, float rootChord, float tipChord, float sweep, float thickRoot, float thickTip,
             float s0 = 0, float s1 = 1, float f0 = 0, float f1 = 1, int ns = 1);
  Mark mark() const { return {v.size(), idx.size()}; }
  void mirror(Mark m);  // add x-mirrored copy of everything added since mark
  MB mirroredCopy() const;
  void append(const MB& o, V3 pos, float yaw = 0, float scale = 1.f);
  void transform(const M4& m);
  void clear() { v.clear(); idx.clear(); }
};

enum Role {
  R_BODY, R_CANOPY, R_ELEV_L, R_ELEV_R, R_RUD_L, R_RUD_R, R_AIL_L, R_AIL_R, R_GEAR_NOSE, R_GEAR_L, R_GEAR_R,
  R_AIRBRAKE, R_ROTOR, R_TAILROTOR, R_PROP, R_FLAME, R_TURRET, R_DISH, R_LAUNCHER, R_GUNBARREL, R_BLUR
};
struct Part { Mesh mesh; Role role = R_BODY; V3 pivot; V3 axis{0, 1, 0}; float gain = 1; };
struct Hardpoint { V3 pos; int cls; };

struct Model {
  const char* name = "";
  std::vector<Part> parts;
  Mesh cockpit;
  bool hasCockpit = false;
  V3 eye;              // pilot eye (model space)
  float radius = 5;
  float length = 10, span = 10;
  V3 muzzle;           // gun muzzle (model space)
  std::vector<Hardpoint> hp;
  std::vector<V3> exhaust;          // afterburner / engine glow points
  std::vector<V3> gearPts;          // contact points (nose first)
  float gearTopY = 0;
  MB body;                          // CPU copy of body geometry (for static batching)
};

struct Anim {
  float elev = 0, ail = 0, rud = 0;   // -1..1
  float gear = 1;                     // 1 extended
  float brake = 0;
  float rotor = 0, tail = 0;          // angles (rad)
  float ab = 0;                       // afterburner 0..1
  float throttle = 0;
  float turret = 0, gunElev = 0, dish = 0;
  bool cockpitView = false;
  bool noFlame = false;
};

enum ModelId {
  M_F16, M_F22, M_A10, M_AH64, M_UH60, M_C130, M_FLANKER, M_MI28, M_NOVA, M_DRONE, M_DRONE2,
  M_TANK, M_TRUCK, M_APC, M_SAM, M_RADARTRUCK, M_AAA, M_RADARSTN,
  M_HANGAR, M_TOWER, M_BUNKER, M_FUELTANK, M_WAREHOUSE, M_HOUSE, M_SHIP, M_PILOT, M_TENT, M_ANTENNA, M_CRATE,
  M_AIM9, M_AIM120, M_AGM, M_BOMB, M_ROCKETPOD, M_FLAREBALL,
  M_COUNT
};
extern Model gModels[M_COUNT];

void modelsInit();
// pos is camera-relative (world - camera)
void drawModel(int id, V3 relPos, Q q, const Anim& a, V3 tint = V3(1, 1, 1), float damage = 0, float alpha = 1.f, float scale = 1.f);
void drawMeshRel(const Mesh& m, V3 relPos, Q q, V3 tint = V3(1, 1, 1), float alpha = 1.f, float emissive = 1.f, float scale = 1.f);
void modelsBegin();   // bind shader + state
void modelsEnd();
void drawModelGlow();                                       // engine flames and rotor discs of everything drawn: after the sky, which would cover them
void drawBeam(V3 relA, V3 relB, float width, V3 col);      // laser
void drawShield(V3 relPos, Q q, V3 radii, V3 col, float hit, float time);
void drawBlobShadow(V3 relPos, float yaw, float len, float wid, float alpha);

// Static scenery meshes
MB buildRunway(float length, float width, bool lights);
MB buildHelipad(float r);
