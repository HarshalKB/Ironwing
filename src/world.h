// Procedural terrain world: generation, queries, rendering (terrain, water, sky, clouds, trees)
#pragma once
#include "gfx.h"
#include <vector>

enum Theme { TH_TEMPERATE = 0, TH_DESERT = 1, TH_ARCTIC = 2 };

struct Atmosphere {
  V3 sunDir{0.4f, 0.7f, 0.3f};
  V3 sunCol{3.2f, 2.9f, 2.5f};
  V3 skyTop{0.12f, 0.28f, 0.62f};
  V3 skyHor{0.58f, 0.70f, 0.86f};
  float fogDensity = 0.000030f;
  float fogHeightFalloff = 0.00022f;
  float cloudAlt = 3200.f;
  float cloudCover = 0.45f;
  float night = 0.f;
};

struct Stamp { float x, z, r, blend, h; bool autoH; };

struct Canyon {
  std::vector<V3> p, spires;   // centre line, a point every 40 m; rock towers (y = height)
  float w = 0, wall = 0, rise = 0;  // half width of the floor, width of the slopes (0: cliffs), plateau height
  int id = 0; const char* name = "";
  float length() const { return (p.size() - 1) * 40.f; }
  V3 at(float s) const; V3 dir(float s) const;
  float halfWidth(float s) const, ends(float s, float fade) const;
};
struct Cave {                  // a roofed stretch of canyon
  int canyon = 0; bool arch = false; const char* name = "";
  float s0 = 0, s1 = 0, high = 0, W = 0; int ns = 0, nd = 0;
  std::vector<V3> c, r;        // rows across the canyon: centre and direction to the right
  std::vector<float> bot, top; // roof underside and upper side, ns rows of nd
  float x0 = 0, x1 = 0, z0 = 0, z1 = 0;
};

struct World {
  static const int N = 4096;
  static constexpr float SIZE = 48000.f;
  std::vector<float> hf;       // heights (m)
  std::vector<uint8_t> paint;  // roads / base surfaces
  float hMin = -300, hRange = 3000;
  int theme = TH_TEMPERATE;
  uint32_t seed = 1;
  Atmosphere atmo;
  bool ready = false;

  // generation
  void generate(uint32_t seed, int theme);
  void carveCanyons(const std::vector<V3>& bases, const std::vector<float>& yaw);   // bases: y = height, yaw = runway direction
  std::vector<Canyon> canyons; std::vector<Cave> caves; std::vector<uint8_t> gorge; std::vector<Mesh> roofMesh;
  void buildRoofs();
  float stamp(const Stamp& s);  // flatten terrain; returns the plateau height
  std::vector<uint8_t> cloudCpu;  // copy of cloud noise for CPU queries
  float cloudDensityAt(float x, float z, float t) const;
  void paintDisc(float x, float z, float r, float v);
  void paintRoad(V3 a, V3 b, float width, float v = 0.45f, uint32_t seed = 0);
  void finalize(const Atmosphere& a);  // bake lighting, upload textures

  // queries
  float heightAt(float x, float z) const;       // terrain height (may be < 0 under sea)
  float groundAt(float x, float z) const { return std::max(heightAt(x, z), 0.f); }  // surface incl. sea
  bool roofAt(float x, float z, float& bot, float& top, float* inside = nullptr) const;   // cave roof or arch over this spot
  float floorAt(V3 p) const;                    // surface below p: ground, sea or the top of a cave roof
  float coverAt(float x, float z) const;        // highest surface: ground or roof
  bool inRoof(V3 p) const;                      // inside the rock of a cave roof
  bool solidAt(V3 p) const;                     // inside any rock
  float darkAt(V3 p) const;                     // 0 outside .. 1 deep in a cave
  float vegetationAt(float x, float z, float h, float slope) const;
  V3 clearPoint(const Canyon& c, float s) const;   // the line down a canyon that keeps clear of the rock towers
  const Canyon* nearestCanyon(V3 p, float& along, float& across) const;
  bool inGorge(float x, float z, float margin) const;
  V3 normalAt(float x, float z) const;
  V3 floorNormal(V3 p) const;
  bool pavedAt(float x, float z) const;         // runway, apron or road surface (anything painted)
  bool rayBlocked(V3 a, V3 b, float step = 60.f) const;  // true if terrain intersects segment
  float flatness(float x, float z, float r) const;
  bool findSpot(Rng& rng, V3& out, float minH, float maxH, float flatTol, float flatR, float edgeMargin, const std::vector<V3>& avoid, float avoidDist, int tries = 800) const;
  bool waterAt(float x, float z) const { return heightAt(x, z) < -0.5f; }

  bool inside(float x, float z, float margin = 0) const { float h = SIZE * 0.5f - margin; return fabsf(x) < h && fabsf(z) < h; }

  // rendering
  void initGL(int quality);
  void setQuality(int q);
  void drawTerrain();
  void drawRoofs();
  void drawWater();
  void drawSky();
  void drawClouds();
  void drawTrees();
  void bindTextures();
  GLuint texHeight = 0, texNormal = 0, texPaint = 0, texDetail = 0, texCloud = 0;

  // internals
  Shader shTerrain, shRoof, shWater, shSky, shCloud, shTree;
  GLuint ringVao = 0, ringVbo = 0, ringEbo = 0;
  Mesh treeMesh;
  int ringN = 128, ringLevels = 7;
  float ringS0 = 12.f;
  int treeGrid = 72;
  float treeSpacing = 34.f;
  int cloudQuality = 2;
  bool glInited = false;
  void drawRings(Shader& sh, bool water);
};
extern World gWorld;

enum TimeOfDay { TOD_MORNING = 0, TOD_DAY = 1, TOD_DUSK = 2, TOD_NIGHT = 3 };
enum Weather { WX_CLEAR = 0, WX_SCATTERED = 1, WX_OVERCAST = 2, WX_HAZE = 3 };
Atmosphere makeAtmosphere(int tod, int weather, float sunAzimuth);
// fills gEnv for rendering from the given camera; returns view-projection (camera-relative)
void setCameraEnv(V3 pos, Q orient, float fovy, float aspect, float time, float znear = 0.4f);
