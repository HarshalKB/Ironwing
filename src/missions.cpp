#include "progress.h"
// World layout, random mission generation, objective tracking, free roam
#include "sim.h"
#include <cstdio>

enum ObjType { OB_DESTROY = 8, OB_REACH = 1, OB_LAND = 2, OB_PICKUP = 3, OB_ESCORT = 4, OB_RTB = 5, OB_CHECK = 6, OB_DROP = 7, OB_WAVES = 9, OB_NEST = 10, OB_CHASE = 11, OB_CRYSTALS = 12 };

static std::vector<V3> sVillages;
static std::vector<V3> sOutposts;
static const char* kCallsigns[] = {"Falcon", "Viper", "Raven", "Condor", "Osprey", "Kestrel", "Harrier", "Eagle", "Phoenix", "Talon"};

const char* missionTypeName(int t) {
  switch (t) {
    case MT_FREE: return "FREE ROAM";
    case MT_INTERCEPT: return "CANYON RUN";
    case MT_STRIKE: return "APPROACH AND LANDING";
    case MT_ESCORT: return "FORMATION ESCORT";
    case MT_RECON: return "AERIAL SURVEY";
    case MT_RESCUE: return "SEARCH AND RESCUE";
    case MT_INSERT: return "CARGO DELIVERY";
    case MT_CAS: return "TARGET PRACTICE";
    case MT_DRONES: return "DRONE ATTACK";
    case MT_CHASE: return "CANYON CHASE";
    case MT_NEST: return "DRONE NEST";
    case MT_HUNT: return "CRYSTAL HUNT";
    case MT_CANRESCUE: return "CANYON RESCUE";
    default: return "MISSION";
  }
}
const char* missionTypeBlurb(int t) {
  switch (t) {
    case MT_INTERCEPT: return "Race through a canyon and its caves, from gate to gate, without leaving it.";
    case MT_STRIKE: return "Fly to a distant airfield and make a safe landing.";
    case MT_ESCORT: return "Fly in formation with a transport aircraft all the way to its destination.";
    case MT_RECON: return "Overfly survey sites and hold position to photograph them.";
    case MT_RESCUE: return "Land beside a stranded survivor, load them, and return to base.";
    case MT_INSERT: return "Deliver cargo to a remote outpost landing zone.";
    case MT_CAS: return "Clear a weapons range of ground targets and drones.";
    default: return "";
  }
}

static V3 dirFromYaw(float yaw) { return V3(-sinf(yaw), 0, -cosf(yaw)); }  // aircraft forward for a given yaw

void clearGame() {
  for (auto& d : G.decor) d.mesh.destroy();
  G.navMode = std::min(G.navMode, 0); G.scope = G.chasing = false;
  G.units.clear(); G.projs.clear(); G.bases.clear(); G.msgs.clear(); G.sounds.clear(); G.decor.clear();
  for (auto& p : G.parts) p.alive = false;
  G.mission = Mission();
  G.player = -1; G.target = -1; G.time = 0; G.kills = 0; G.score = 0; G.deaths = 0; G.shake = 0; G.hurt = 0; G.flash = 0;
  G.autopilot = false; G.respawn = false; G.tipT = 0; G.stickX = G.stickY = 0; G.resupplied = false; G.resupplyT = 0; G.paused = false;
  sVillages.clear(); sOutposts.clear();
  clearExplore();
  G.wave = 0; G.waveT = -1; G.flares = fullFlares(); G.flareCool = 0;
}

static bool pickSpot(Rng& r, V3& out, float minH, float maxH, float tol, float fr, const std::vector<V3>& avoid, float avoidD, float margin = 5000.f) {
  for (int k = 0; k < 4; k++)
    if (gWorld.findSpot(r, out, minH, maxH, tol * (1 + k), fr, margin, avoid, avoidD, 600)) return true;
  return gWorld.findSpot(r, out, 3.f, 3000.f, 9999.f, fr, margin * 0.5f, std::vector<V3>(), 0, 2000);
}

static Base makeBase(Rng& r, V3 p, const char* name, Team team, bool runway) {
  Base b;
  Stamp s{p.x, p.z, 1100.f, 650.f, 0, true};
  b.groundY = gWorld.stamp(s);
  b.pos = V3(p.x, b.groundY, p.z);
  b.yaw = r.range(0, 2 * PI);
  b.hasRunway = runway;
  b.team = team; b.name = name;
  V3 ax(sinf(b.yaw), 0, cosf(b.yaw));
  V3 side(ax.z, 0, -ax.x);
  b.helipad = b.pos + side * 130.f + ax * 200.f;
  gWorld.paintDisc(p.x, p.z, 520.f, 1.0f);
  if (runway) gWorld.paintRoad(b.pos - ax * (b.length * 0.5f + 80.f), b.pos + ax * (b.length * 0.5f + 80.f), 110.f, 0.3f, 5);
  return b;
}

static void addRoad(V3 a, V3 b, uint32_t seed) { gWorld.paintRoad(a, b, 34.f, 0.45f, seed); }

static void buildAtmosphereAndFinalize(int tod, int wx, Rng& r) {
  Atmosphere a = makeAtmosphere(tod, wx, r.range(0, 2 * PI));
  gWorld.finalize(a);
}

void buildDecorFromBases() {
  for (auto& d : G.decor) d.mesh.destroy();
  G.decor.clear();
  auto flush = [&](MB& mb, V3 c, float rad) {
    if (mb.idx.empty()) return;
    Game::Decor d; d.mesh.upload(mb.v, mb.idx); d.center = c; d.radius = rad;
    G.decor.push_back(d);
  };
  Rng r(G.mission.seed + 99);
  for (auto& b : G.bases) {
    MB mb;
    V3 ax(sinf(b.yaw), 0, cosf(b.yaw)), side(ax.z, 0, -ax.x);
    if (b.hasRunway) {
      MB rw = buildRunway(b.length, b.width, true);
      mb.append(rw, b.pos, b.yaw);
      // taxiway + apron
      MB ap;
      ap.color(V3(0.3f, 0.3f, 0.29f), 0.05f);
      ap.quadN(V3(-190, 0.1f, -260), V3(190, 0.1f, -260), V3(190, 0.1f, 260), V3(-190, 0.1f, 260), V3(0, 1, 0));
      ap.color(V3(0.28f, 0.28f, 0.27f), 0.05f);
      ap.quadN(V3(-14, 0.12f, 0), V3(14, 0.12f, 0), V3(14, 0.12f, 300), V3(-14, 0.12f, 300), V3(0, 1, 0));
      mb.append(ap, b.pos + side * 190.f - ax * 100.f, b.yaw);
      // buildings
      Model& H = gModels[M_HANGAR];
      for (int i = 0; i < 3; i++) mb.append(H.body, b.pos + side * 300.f + ax * (-220.f + i * 70.f), b.yaw + PI * 0.5f * 1);
      mb.append(gModels[M_TOWER].body, b.pos + side * 120.f - ax * 60.f, b.yaw);
      mb.append(gModels[M_FUELTANK].body, b.pos + side * 160.f + ax * 330.f, b.yaw);
      mb.append(gModels[M_WAREHOUSE].body, b.pos + side * 240.f + ax * 140.f, b.yaw + PI * 0.5f);
      mb.append(gModels[M_ANTENNA].body, b.pos + side * 90.f + ax * 20.f, 0);
    }
    mb.append(buildHelipad(14.f), b.helipad, b.yaw);
    flush(mb, b.pos, 1800.f);
  }
  // glowing crystals along the walls of the caves, to steer by
  for (auto& v : gWorld.caves) {
    if (v.arch) continue;
    MB mb; V3 mid = v.c[v.ns / 2]; Rng q((uint64_t)(v.s0 * 10.f) + G.mission.seed);
    for (int i = 5, k = 0; i < v.ns - 4; i += 5, k++) {
      float sd = k & 1 ? 1.f : -1.f, d = 20.f; V3 in = v.r[i] * -sd;
      while (d < v.W && gWorld.heightAt(v.c[i].x + v.r[i].x * d * sd, v.c[i].z + v.r[i].z * d * sd) < 30.f) d += 3.f;
      V3 at = v.c[i] + v.r[i] * (sd * d); at.y = gWorld.heightAt(at.x, at.z) - 3.f;
      V3 col = (k / 2) % 2 ? V3(1.0f, 0.18f, 0.75f) : V3(0.10f, 0.75f, 1.0f);
      mb.color(col * 0.9f, 0.6f, 1.6f);
      for (int n = 0; n < 6; n++) {
        V3 dir = norm(in * q.range(0.5f, 1.3f) + V3(0, q.range(0.3f, 1.2f), 0) + V3(-v.r[i].z, 0, v.r[i].x) * q.range(-0.8f, 0.8f));
        float L = q.range(9, 24); mb.cyl(at, at + dir * L, L * 0.10f, 0.15f, 5, false, false);
      }
    }
    flush(mb, mid, v.s1 - v.s0);
  }
  // villages
  for (auto& v : sVillages) {
    MB mb;
    int n = r.irange(7, 13);
    for (int i = 0; i < n; i++) {
      float a = r.range(0, 2 * PI), d = r.range(15, 140);
      float x = v.x + cosf(a) * d, z = v.z + sinf(a) * d;
      float y = gWorld.heightAt(x, z);
      if (y < 2.f) continue;
      MB* src = &gModels[r.chance(0.12f) ? M_WAREHOUSE : M_HOUSE].body;
      MB tinted = *src;
      float t = r.range(0.75f, 1.2f);
      for (auto& vt : tinted.v) if (vt.c[0] > 0.3f) { vt.c[0] *= t; vt.c[1] *= r.range(0.9f, 1.05f); }
      mb.append(tinted, V3(x, y - 0.3f, z), r.range(0, PI));
    }
    flush(mb, v, 250.f);
  }
  for (auto& o : sOutposts) {
    MB mb;
    mb.append(buildHelipad(14.f), o, 0);
    for (int i = 0; i < 4; i++) {
      float a = i * PI * 0.5f + 0.6f;
      mb.append(gModels[M_TENT].body, o + V3(cosf(a) * 38.f, 0, sinf(a) * 38.f), a);
    }
    mb.append(gModels[M_CRATE].body, o + V3(0, 0, -30.f), 0.3f);
    mb.append(gModels[M_ANTENNA].body, o + V3(45.f, 0, 40.f), 0);
    flush(mb, o, 120.f);
  }
}

void initGameWorld() {}

static float minGearY(int type) {
  float m = 0;
  for (auto& g : gModels[type].gearPts) m = std::min(m, g.y);
  return -m;
}

// Parked and ready to go: jets at the start of the runway, helicopters on the pad. along, side: metres from the usual spot
int spawnParked(int type, const Base& b, float along, float sideways) {
  G.energy = 100; G.energyWait = G.shieldWait = 0; G.boostKey = false;
  V3 ax(sinf(b.yaw), 0, cosf(b.yaw)), side(ax.z, 0, -ax.x);
  if (gDefs[type].kind == K_HELI) {
    V3 p = b.helipad + ax * along + side * sideways;
    int id = spawnUnit(type, T_FRIEND, V3(p.x, gWorld.groundAt(p.x, p.z) + minGearY(type) + 0.05f, p.z), b.yaw, AI_PLAYER, false);
    Unit* u = U(id); u->rotorSpd = 0.f; u->cColl = u->coll = 0.f;
    return id;
  }
  V3 p = b.pos - ax * (b.length * 0.5f - std::min(160.f, b.length * 0.05f) - along) + side * sideways;
  // aircraft forward is (-sin, -cos), so face along +axis with yaw + pi
  return spawnUnit(type, T_FRIEND, V3(p.x, b.groundY + minGearY(type) + 0.12f, p.z), b.yaw + PI, AI_PLAYER, false);
}

bool playerTipped() { return playerUnit() && G.tipT > 1.f; }
void playerFlipUpright() {
  Unit* u = playerUnit();
  if (!u || !playerTipped()) return;
  V3 f = qfwd(u->q); f.y = 0;
  if (len(f) < 0.2f) { f = qup(u->q); f.y = 0; }         // standing on its nose: any level direction will do
  f = norm(f);
  float gh = gWorld.floorAt(u->pos);
  V3 n = gWorld.floorNormal(u->pos);
  u->q = qlook(norm(f - n * dot(f, n)), n);
  u->pos.y = gh + minGearY(u->type) + 0.3f;
  u->vel = u->w = V3();
  u->wantGear = true; u->gearPos = 1; u->anim.gear = 1; u->gearHit = 0;
  u->cThrottle = u->throttle = 0; u->wantLift = false;
  if (u->kind == K_HELI) u->cColl = u->coll = 0;
  G.tipT = 0; G.stickX = G.stickY = 0; G.autopilot = false;
  addMsg("BACK ON ITS WHEELS", 0xFF60FF60u);
}

void placePlayer(bool onRunway) {
  if (G.bases.empty()) return;
  Base& b = G.bases[0];
  Unit* old = U(G.player);
  if (old) old->alive = false;
  int type = G.craft;
  bool heli = gDefs[type].kind == K_HELI;
  V3 ax(sinf(b.yaw), 0, cosf(b.yaw));
  int id;
  if (onRunway) {
    id = spawnParked(type, b, 0, 0);
  } else {
    V3 p = b.pos + ax * 600.f;
    float alt = heli ? 350.f : 1400.f;
    id = spawnUnit(type, T_FRIEND, V3(p.x, b.groundY + alt, p.z), b.yaw + PI, AI_PLAYER, true);
    Unit* u = U(id);
    if (heli) { u->vel = V3(); u->rotorSpd = 1.f; u->cColl = u->coll = heliFor(type).hoverColl; }
  }
  Unit* u = U(id);
  u->isPlayer = true;
  u->maxHp *= 1.f + 0.2f * upg(UP_ARMOR); u->hp = u->maxHp; G.flares = fullFlares();
  G.player = id;
  G.craft = type;
  G.autopilot = false;
  Q q = u->q;
  G.apHdg = atan2f(qfwd(q).x, -qfwd(q).z);
  G.apAlt = u->pos.y; G.apSpd = std::max(u->speed, 120.f);
}

// ------------------------------------------------------------------ world building
static void buildWorld(uint32_t seed, int theme, int tod, int wx, Rng& r, int nVillages, bool traffic) {
  gWorld.generate(seed, theme);
  std::vector<V3> avoid;
  V3 p;
  pickSpot(r, p, 12, 400, 55, 900, avoid, 0, 7000);
  G.bases.push_back(makeBase(r, p, "HOME AIRBASE", T_FRIEND, true));
  avoid.push_back(p);
  V3 p2;
  pickSpot(r, p2, 8, 500, 55, 900, avoid, 15000, 6000);
  G.bases.push_back(makeBase(r, p2, "FORWARD AIRFIELD", T_FRIEND, true));
  avoid.push_back(p2);
  gWorld.carveCanyons({G.bases[0].pos, G.bases[1].pos}, {G.bases[0].yaw, G.bases[1].yaw});
  for (int i = 0; i < nVillages; i++) {
    V3 v;
    if (pickSpot(r, v, 6, 700, 18, 150, avoid, 2500, 3000)) { sVillages.push_back(v); avoid.push_back(v); }
  }
  // roads: home -> villages (nearest chain)
  V3 cur = G.bases[0].pos;
  std::vector<V3> pts = sVillages;
  for (int i = 0; i < (int)pts.size() && i < 6; i++) {
    int best = -1; float bd = 1e9f;
    for (int j = 0; j < (int)pts.size(); j++) { if (pts[j].y > 1e8f) continue; float d = dist2d(cur, pts[j]); if (d < bd) { bd = d; best = j; } }
    if (best < 0) break;
    addRoad(cur, pts[best], seed + i);
    cur = pts[best]; pts[best].y = 1e9f;
  }
  addRoad(G.bases[0].pos, G.bases[1].pos, seed + 77);
  (void)traffic;
}

static void finishWorld(int tod, int wx, Rng& r, bool traffic) {
  buildAtmosphereAndFinalize(tod, wx, r);
  buildDecorFromBases();
  // parked aircraft on the apron of the home base
  if (!G.bases.empty()) {
    Base& b = G.bases[0];
    V3 ax(sinf(b.yaw), 0, cosf(b.yaw)), side(ax.z, 0, -ax.x);
    int types[3] = {M_F16, M_A10, M_UH60};
    for (int i = 0; i < 3; i++) {
      V3 p = b.pos + side * 230.f + ax * (-120.f + i * 80.f);
      float gy = gWorld.groundAt(p.x, p.z);
      int id = spawnUnit(types[i], T_FRIEND, V3(p.x, gy + minGearY(types[i]), p.z), b.yaw + 0.8f, AI_STATIC, false);
      U(id)->kind = gDefs[types[i]].kind;
    }
  }
  if (traffic && G.bases.size() > 1) {
    for (int i = 0; i < 2; i++) {
      V3 a = G.bases[0].pos, c = G.bases[1].pos;
      int id = spawnUnit(M_C130, T_FRIEND, V3(i ? c.x : a.x, 1800.f + i * 400.f, i ? c.z : a.z) + V3(i * 400.f, 0, 0), r.range(0, 6), AI_ROUTE, true);
      Unit* u = U(id);
      u->route = {V3(a.x, 1800.f + i * 400.f, a.z), V3(c.x, 1800.f + i * 400.f, c.z)};
      u->wp = i;
      snprintf(u->name, sizeof u->name, "Cargo %d", i + 1);
    }
  }
}

// Weapons range: unarmed ground targets plus drones circling above. Call before the world is finalized.
static std::vector<int> spawnRange(Rng& r, V3 c, int nGround, int nDrones) {
  std::vector<int> ids;
  gWorld.paintDisc(c.x, c.z, 220.f, 0.3f);   // clears trees around the targets
  const int models[3] = {M_TANK, M_TRUCK, M_APC};
  for (int i = 0; i < nGround; i++) {
    float a = i * 2 * PI / nGround + r.range(-0.3f, 0.3f), d = r.range(35.f, 160.f);
    float x = c.x + cosf(a) * d, z = c.z + sinf(a) * d;
    int id = spawnUnit(models[i % 3], T_ENEMY, V3(x, gWorld.groundAt(x, z), z), r.range(0, 6.28f), AI_STATIC, false);
    ids.push_back(id);
  }
  for (int i = 0; i < nDrones; i++) {
    float alt = std::max(c.y, 0.f) + 550.f + i * 150.f, rad = 1400.f + i * 300.f;
    V3 start(c.x + rad, alt, c.z);
    int id = spawnUnit(M_FLANKER, T_ENEMY, start, 0, AI_ROUTE, true);
    Unit* u = U(id);
    u->tag = 1;
    u->route = {V3(c.x, alt, c.z + rad), V3(c.x - rad, alt, c.z), V3(c.x, alt, c.z - rad), V3(c.x + rad, alt, c.z)};
    u->wp = 0;
    ids.push_back(id);
  }
  return ids;
}

// ------------------------------------------------------------------ mission generation
static Objective mkObj(int type, const std::string& text, V3 pos, float rad) {
  Objective o; o.type = type; o.text = text; o.pos = pos; o.radius = rad; return o;
}

void generateMission(int type, uint32_t seed, int craft, int tod, int wx, int theme) {
  clearGame();
  G.craft = craft;
  Rng r(seed);
  bool heli = gDefs[craft].kind == K_HELI;
  // pick a suitable mission if requested type does not fit the aircraft
  if (heli && (type == MT_INTERCEPT || type == MT_STRIKE)) type = r.chance(0.5f) ? MT_RESCUE : MT_INSERT;
  if (type == MT_CAS && gDefs[craft].ammo[W_GUN] == 0) type = MT_RECON;   // unarmed aircraft
  if (heli && type == MT_CHASE) type = MT_NEST;
  if (!heli && type == MT_CANRESCUE) type = MT_HUNT;
  if (!heli && (type == MT_RESCUE || type == MT_INSERT)) type = r.chance(0.5f) ? MT_RECON : MT_ESCORT;
  Mission& M = G.mission;
  M.type = type; M.seed = seed; M.difficulty = gSet.difficulty;
  M.callsign = kCallsigns[r.irange(0, 9)];
  M.title = missionTypeName(type);
  int nVill = 5;
  buildWorld(seed, theme, tod, wx, r, nVill, false);
  Base& home = G.bases[0];
  std::vector<V3> avoid{home.pos, G.bases[1].pos};
  for (auto& v : sVillages) avoid.push_back(v);
  char buf[512];
  auto site = [&](float minD, float maxD, V3 from, V3& out) {
    for (int t = 0; t < 40; t++) {
      V3 c;
      if (!pickSpot(r, c, 6, 600, 22, 120, avoid, 2200, 4500)) continue;
      float d = dist2d(c, from);
      if (d >= minD && d <= maxD) { out = c; return true; }
    }
    return pickSpot(r, out, 6, 800, 40, 100, avoid, 1500, 4500);
  };
  // the canyon missions use one of the two canyons with cliffs
  int ci = -1; { std::vector<int> can; for (int i = 0; i < (int)gWorld.canyons.size(); i++) if (gWorld.canyons[i].wall <= 0) can.push_back(i); if (!can.empty()) ci = can[hash32(seed + 11) % can.size()]; }
  if (ci < 0 && (type == MT_CHASE || type == MT_NEST || type == MT_HUNT || type == MT_CANRESCUE)) { type = M.type = MT_RECON; M.title = missionTypeName(type); }
  auto goHome = [&] { if (heli) M.obj.push_back(mkObj(OB_RTB, "Return to base and land", home.helipad, 250.f)); else M.obj.push_back(mkObj(OB_LAND, "Return to base and land", home.pos, 1000.f)); };
  // a dry, open spot on the canyon floor, on the side away from the river
  auto floorSpot = [&](const Canyon& c, float s, int cave) {   // cave: 0 under the open sky, 1 under a roof
    for (int t = 0; t < 40; t++, s += 25.f) {
      V3 f = c.dir(s); float W = c.halfWidth(s), sd = sinf(s / 210.f) > 0 ? -1.f : 1.f; V3 p = c.at(s) + V3(-f.z, 0, f.x) * (sd * W * 0.42f);
      p.y = gWorld.heightAt(p.x, p.z); float rb, rt; bool ok = p.y > 4.f && gWorld.normalAt(p.x, p.z).y > 0.985f && (int)gWorld.roofAt(p.x, p.z, rb, rt) == cave; for (auto& q : c.spires) if (dist2d(q, p) < 110.f) ok = false;
      if (ok || t == 39) return p;
    }
    return c.at(s);
  };
  switch (type) {
    case MT_CHASE: {
      const Canyon& c = gWorld.canyons[ci];
      Objective o = mkObj(OB_CHASE, "Shoot down the courier drone before it leaves the canyon", c.at(2000.f), 300.f);
      o.units.push_back(spawnRunner(ci)); M.obj.push_back(o); goHome();
      snprintf(buf, sizeof buf, "%s, a courier drone is hiding in the %s. It runs for the far end as soon as you come close. Follow it down the canyon and shoot it down before it gets away. It has three sets of flares, each good against one missile. After that it takes two hits, or use the cannon or laser from the start.", M.callsign.c_str(), c.name);
      M.brief = buf; break;
    }
    case MT_NEST: {
      const Canyon& c = gWorld.canyons[ci];
      Objective o = mkObj(OB_NEST, "Destroy the generators in the canyon (4 left)", c.at(c.length() * 0.3f), 300.f);
      for (int i = 0; i < 4; i++) {
        V3 p = floorSpot(c, c.length() * (0.24f + 0.15f * i), 0); int id = spawnUnit(M_FUELTANK, T_ENEMY, p, r.range(0, 6), AI_STATIC, false);
        snprintf(U(id)->name, sizeof U(id)->name, "Drone generator"); o.units.push_back(id);
      }
      startNest(seed); M.obj.push_back(o); goHome();
      snprintf(buf, sizeof buf, "%s, someone has hidden a drone nest in the %s. Four generators on the canyon floor keep launching armed drones. Destroy all four and every drone falls. You carry extra homing missiles; press U for flares.", M.callsign.c_str(), c.name);
      M.brief = buf; break;
    }
    case MT_HUNT: {
      const Canyon& c = gWorld.canyons[ci]; int n = 10;
      placeHunt(seed, ci, n); n = (int)gCrystals.size();
      M.obj.push_back(mkObj(OB_CRYSTALS, "Collect the crystals", c.at(1000.f), 100.f)); goHome();
      M.timeLimit = (c.length() + dist2d(home.pos, c.at(0))) / (heli ? 32.f : 75.f) + 240.f;
      snprintf(buf, sizeof buf, "%s, %d golden energy crystals lie along the %s, some of them inside caves. Fly through each one to collect it, then come home. You have %d minutes. Missed one? Turn round and try again.", M.callsign.c_str(), n, c.name, (int)(M.timeLimit / 60));
      M.brief = buf; break;
    }
    case MT_CANRESCUE: {
      const Canyon& c = gWorld.canyons[ci]; float where[2] = {c.length() * 0.25f, c.length() * 0.6f}; int in2 = 0;
      for (int i = (int)gWorld.caves.size() - 1; i >= 0; i--) { auto& v = gWorld.caves[i]; if (v.canyon == ci && !v.arch && v.s0 > c.length() * 0.35f) { where[1] = v.s0 + 80.f; in2 = 1; } }   // the second one shelters in a cave
      for (int i = 0; i < 2; i++) {
        V3 p = floorSpot(c, where[i], i ? in2 : 0); int id = spawnUnit(M_PILOT, T_FRIEND, p, r.range(0, 6), AI_STATIC, false);
        Objective o = mkObj(OB_PICKUP, i ? (in2 ? "Land within 70 m of the second climber, inside the cave" : "Land within 70 m of the second climber") : "Land within 70 m of the first climber", p, 70.f);
        o.units.push_back(id); o.timer = 6.f; o.hidden = i > 0; M.obj.push_back(o);
      }
      goHome(); M.timeLimit = 1500;
      snprintf(buf, sizeof buf, "%s, two climbers are stuck in the %s. %s Fly in, land beside each of them and bring them home.", M.callsign.c_str(), c.name, in2 ? "One waits on the canyon floor, the other took shelter in a cave: mind the rotor in there." : "Both wait on the canyon floor.");
      M.brief = buf; break;
    }
    case MT_CAS: {
      V3 s;
      site(4000, 9000, home.pos, s);
      Objective o = mkObj(OB_DESTROY, "Destroy all targets on the range", s, 300.f);
      o.units = spawnRange(r, s, 6, 2);
      M.obj.push_back(o);
      if (heli) M.obj.push_back(mkObj(OB_RTB, "Return to base and land", home.helipad, 250.f));
      else M.obj.push_back(mkObj(OB_LAND, "Return to base and land", home.pos, 1000.f));
      snprintf(buf, sizeof buf, "%s, the weapons range %d km out is set with 6 ground targets and 2 drones. Destroy them all, then come home. SPACE fires the cannon or laser, F fires the selected weapon, R changes weapon, T changes target.", M.callsign.c_str(), (int)(dist2d(home.pos, s) / 1000));
      M.brief = buf;
      break;
    }
    case MT_DRONES: {
      startDrones(seed);
      snprintf(buf, sizeof buf, "Take off and beat %d waves of drones", droneWaves());
      M.obj.push_back(mkObj(OB_WAVES, buf, home.pos, 1000.f));
      M.brief = M.callsign + ", armed drones are coming for the airbase. They hunt in groups, shoot back and dodge. Turn hard when red shots come at you. The bigger hunter drones fire homing missiles: press U for flares. They leave you alone on the ground, so between waves you can land at an airbase to repair and rearm.";
      break;
    }
    case MT_RECON: {
      int n = r.irange(3, 5);
      V3 from = home.pos;
      std::string list;
      for (int i = 0; i < n; i++) {
        V3 s;
        site(6000, 17000, from, s);
        avoid.push_back(s);
        Objective o = mkObj(OB_REACH, "", s, heli ? 500.f : 900.f);
        snprintf(buf, sizeof buf, "Survey site %d: overfly within %d m and hold below %d m AGL", i + 1, (int)o.radius, heli ? 300 : 1200);
        o.text = buf; o.timer = heli ? 4.f : 2.5f;
        o.hidden = i > 0;
        M.obj.push_back(o);
        from = s;
      }
      M.obj.push_back(mkObj(OB_LAND, "Return to base and land", home.pos, 1000.f));
      M.timeLimit = 0;
      snprintf(buf, sizeof buf, "%s, command requests an aerial survey of %d remote sites. Overfly each one, then return and land at %s.", M.callsign.c_str(), n, home.name.c_str());
      M.brief = buf;
      break;
    }
    case MT_INTERCEPT: {
      int n = r.irange(5, 8);
      V3 from = home.pos;
      std::vector<const Canyon*> can; for (auto& c : gWorld.canyons) if (c.wall <= 0) can.push_back(&c);
      if (!can.empty()) {                                  // gates down the length of a canyon
        const Canyon& c = *can[r.irange(0, (int)can.size() - 1)];
        n = std::min(12, (int)((c.length() - 1900.f) / 1300.f) + 1);
        for (int i = 0; i < n; i++) {
          V3 s = c.at(1000.f + i * (c.length() - 2000.f) / (n - 1)); s.y = 75.f;
          Objective o = mkObj(OB_CHECK, "", s, 230.f);
          snprintf(buf, sizeof buf, "Gate %d/%d: follow the canyon, below %d m", i + 1, n, 260);
          o.text = buf; o.hidden = i > 0; o.need = 260;
          M.obj.push_back(o);
        }
        M.obj.push_back(mkObj(OB_LAND, "Land at home base", home.pos, 1000.f));
        M.timeLimit = (c.length() + dist2d(home.pos, c.at(0))) / 95.f + 330.f;
        snprintf(buf, sizeof buf, "%s, fly the %s end to end: %d gates in %d minutes, with caves and arches on the way. Stay below the rim. About 300 to 350 knots is a good speed: slow down before the bends. The small radar shows the canyon ahead, caves in purple.", M.callsign.c_str(), c.name, n, (int)(M.timeLimit / 60));
        M.brief = buf;
        break;
      }
      for (int i = 0; i < n; i++) {
        V3 s;
        site(4000, 11000, from, s);
        avoid.push_back(s);
        Objective o = mkObj(OB_CHECK, "", s, 320.f);
        snprintf(buf, sizeof buf, "Checkpoint %d/%d: pass through below 900 m AGL", i + 1, n);
        o.text = buf; o.hidden = i > 0;
        M.obj.push_back(o);
        from = s;
      }
      M.obj.push_back(mkObj(OB_LAND, "Land at home base", home.pos, 1000.f));
      M.timeLimit = n * 170.f + 240.f;
      snprintf(buf, sizeof buf, "%s, fly the low-level route through %d checkpoints within %d minutes. Stay low, stay smooth.", M.callsign.c_str(), n, (int)(M.timeLimit / 60));
      M.brief = buf;
      break;
    }
    case MT_STRIKE: {
      Base& dst = G.bases[1];
      M.obj.push_back(mkObj(OB_LAND, "Land at the forward airfield", dst.pos, 1000.f));
      M.obj.back().timer = 0;
      M.timeLimit = 900;
      snprintf(buf, sizeof buf, "%s, transfer to the forward airfield (%d km away) and land on its runway. Gear down, flaps out, watch your speed.", M.callsign.c_str(), (int)(dist2d(home.pos, dst.pos) / 1000));
      M.brief = buf;
      break;
    }
    case MT_ESCORT: {
      Base& dst = G.bases[1];
      V3 a = home.pos, c = dst.pos;
      V3 mid((a.x + c.x) * 0.5f + r.range(-4000, 4000), 0, (a.z + c.z) * 0.5f + r.range(-4000, 4000));
      float alt = 1500.f;
      int id = spawnUnit(M_C130, T_FRIEND, V3(a.x + 900, alt, a.z), 0, AI_ROUTE, true);
      Unit* t = U(id);
      V3 d = norm(V3(mid.x - a.x, 0, mid.z - a.z));
      t->q = qlook(d);
      t->route = {V3(mid.x, alt, mid.z), V3(c.x, alt, c.z)};
      t->wp = 0;
      snprintf(t->name, sizeof t->name, "Cargo One");
      Objective o = mkObj(OB_ESCORT, "Stay within 2.5 km of Cargo One until it reaches the forward airfield", c, 900.f);
      o.units.push_back(id); o.timer = 0;
      M.obj.push_back(o);
      M.obj.push_back(mkObj(OB_LAND, "Land at the forward airfield", dst.pos, 1000.f));
      M.timeLimit = 1500;
      snprintf(buf, sizeof buf, "%s, escort transport Cargo One on its flight to the forward airfield. Hold formation off its wing, then land after it arrives.", M.callsign.c_str());
      M.brief = buf;
      break;
    }
    case MT_RESCUE: {
      V3 s;
      site(7000, 16000, home.pos, s);
      float gy = gWorld.groundAt(s.x, s.z);
      int id = spawnUnit(M_PILOT, T_FRIEND, V3(s.x, gy, s.z), r.range(0, 6), AI_STATIC, false);
      sOutposts.push_back(V3(s.x + 60, gy, s.z + 20));
      Objective o = mkObj(OB_PICKUP, "Land within 80 m of the survivor and wait for pickup", V3(s.x, gy, s.z), 80.f);
      o.units.push_back(id); o.timer = 7.f;
      M.obj.push_back(o);
      M.obj.push_back(mkObj(OB_RTB, "Return to base and land", home.helipad, 250.f));
      M.timeLimit = 1500;
      snprintf(buf, sizeof buf, "%s, a survivor is stranded %d km out. Land beside them, pick them up and bring them home to %s.", M.callsign.c_str(), (int)(dist2d(home.pos, s) / 1000), home.name.c_str());
      M.brief = buf;
      break;
    }
    case MT_INSERT: {
      V3 s;
      site(6000, 15000, home.pos, s);
      float gy = gWorld.groundAt(s.x, s.z);
      Stamp st{s.x, s.z, 70.f, 60.f, 0, true};
      float h = gWorld.stamp(st);
      sOutposts.push_back(V3(s.x, h, s.z));
      Objective o = mkObj(OB_DROP, "Land on the pad and unload cargo", V3(s.x, h, s.z), 40.f);
      o.timer = 8.f;
      M.obj.push_back(o);
      M.obj.push_back(mkObj(OB_RTB, "Return to base and land", home.helipad, 250.f));
      M.timeLimit = 1500;
      (void)gy;
      snprintf(buf, sizeof buf, "%s, deliver supplies to the outpost %d km away. Land on the marked pad, unload, and return to base.", M.callsign.c_str(), (int)(dist2d(home.pos, s) / 1000));
      M.brief = buf;
      break;
    }
  }
  finishWorld(tod, wx, r, false);
  // outposts need placement after finalize? decor already built with sOutposts: rebuild for rescue/insert
  buildDecorFromBases();
  placePlayer(true);
  // re-snap rescue pilot height etc.
  for (auto& o : M.obj) if (o.type == OB_PICKUP || o.type == OB_DROP) { o.pos.y = gWorld.groundAt(o.pos.x, o.pos.z); }
  addMsg("MISSION: " + M.title, 0xFFFFFFFFu);
}

void startFreeRoam(uint32_t seed, int craft, int tod, int wx, int theme, bool hostile) {
  (void)hostile;
  clearGame();
  G.craft = craft;
  Rng r(seed);
  G.mission.type = MT_FREE; G.mission.seed = seed; G.mission.title = "FREE ROAM";
  G.mission.brief = "Explore the island at your leisure. Land at any friendly airfield to refuel and repair.";
  buildWorld(seed, theme, tod, wx, r, 8, true);
  // an outpost with a pad for helicopters
  V3 o;
  std::vector<V3> avoid{G.bases[0].pos, G.bases[1].pos};
  if (pickSpot(r, o, 8, 500, 25, 100, avoid, 3000, 5000)) {
    Stamp st{o.x, o.z, 70.f, 60.f, 0, true};
    float h = gWorld.stamp(st);
    sOutposts.push_back(V3(o.x, h, o.z));
  }
  V3 range;
  std::vector<V3> keep{G.bases[0].pos, G.bases[1].pos};
  for (int t = 0; t < 30; t++) {
    if (!pickSpot(r, range, 8, 500, 25, 200, keep, 3000, 5000)) continue;
    if (dist2d(range, G.bases[0].pos) < 9000.f) break;
  }
  spawnRange(r, range, 6, 3);
  finishWorld(tod, wx, r, true);
  placeExplore(seed);
  placePlayer(true);
  addMsg("FREE ROAM - FIND THE CRYSTALS AND PLACES   M: MAP   F1: CONTROLS", 0xFFFFFFFFu);
}

void startBattleWorld(uint32_t seed, int craft, int tod, int wx, int theme) {
  clearGame();
  G.craft = craft;
  Rng r(seed);
  G.mission.type = MT_FREE; G.mission.seed = seed; G.mission.title = "BATTLE";
  buildWorld(seed, theme, tod, wx, r, 8, false);
  buildAtmosphereAndFinalize(tod, wx, r);   // sends the island to the graphics card
  buildDecorFromBases();
}

// ------------------------------------------------------------------ objective tracking
static Objective* activeObj() {
  for (auto& o : G.mission.obj) if (o.status == 0) return &o;
  return nullptr;
}

void updateMission(float dt) {
  Mission& M = G.mission;
  if (M.type == MT_FREE || M.complete || M.failed) {
    if (M.complete || M.failed) M.endTimer += dt;
    return;
  }
  Unit* p = playerUnit();
  if (G.respawn && !p) {
    M.failed = true; M.failReason = "Aircraft destroyed";
    if (M.type == MT_DRONES && G.wave) M.failReason += " - wave " + std::to_string(G.wave) + " of " + std::to_string(droneWaves());
    return;
  }
  if (M.timeLimit > 0 && M.elapsed > M.timeLimit) { M.failed = true; M.failReason = "Out of time"; return; }
  if (!p) return;
  Objective* o = activeObj();
  if (!o) { M.complete = true; addMsg("MISSION COMPLETE", 0xFF60FF60u); return; }
  o->hidden = false;
  float d2 = dist2d(p->pos, o->pos);
  switch (o->type) {
    case OB_DESTROY: {
      int left = 0; float best = 1e12f;
      for (int id : o->units) {
        Unit* t = U(id);
        if (!t || !t->alive) continue;
        left++;
        float d = dist(t->pos, p->pos);
        if (d < best) { best = d; o->pos = t->pos; }
      }
      char b[64]; snprintf(b, sizeof b, "Destroy all targets on the range (%d left)", left);
      o->text = b;
      if (left == 0) { o->status = 1; addMsg("RANGE CLEARED", 0xFF60FF60u); G.score += 500; }
      break;
    }
    case OB_NEST: if (updateNest(*o, dt)) { o->status = 1; G.score += 800; } break;
    case OB_CHASE: {
      Unit* t = U(o->units[0]);
      if (!t || !t->alive) { o->status = 1; addMsg("COURIER SHOT DOWN", 0xFF60FF60u); G.score += 800; break; }
      const Canyon& c = gWorld.canyons[t->tag]; o->pos = t->pos;
      char b[96]; snprintf(b, sizeof b, t->wp ? "Shoot down the courier drone: %.1f km to the end of the canyon" : "Fly to the courier drone hiding in the canyon", std::max(0.f, c.length() - 700.f - t->captureT) / 1000.f); o->text = b;
      if (t->captureT > c.length() - 700.f) { M.failed = true; M.failReason = "The courier got away"; }
      break;
    }
    case OB_CRYSTALS: {
      V3 q; int left = crystalsLeft(p->pos, q), n = (int)gCrystals.size();
      if (!left) { o->status = 1; addMsg("ALL CRYSTALS COLLECTED", 0xFF60FF60u); G.score += 600; break; }
      o->pos = q; char b[64]; snprintf(b, sizeof b, "Collect the crystals (%d of %d)", n - left, n); o->text = b;
      break;
    }
    case OB_WAVES: if (updateWaves(*o, dt)) o->status = 1; break;
    case OB_REACH: {
      bool inside = d2 < o->radius && p->agl < (gDefs[p->type].kind == K_HELI ? 300.f : 1200.f);
      if (inside) { o->progress += dt; if (o->progress >= o->timer) { o->status = 1; addMsg("SITE SURVEYED", 0xFF60FF60u); G.score += 250; } }
      else o->progress = std::max(0.f, o->progress - dt * 0.5f);
      break;
    }
    case OB_CHECK:
      if (d2 < o->radius && (o->need ? p->pos.y < o->need : p->agl < 900.f)) { o->status = 1; addMsg("CHECKPOINT", 0xFF60FF60u); G.score += 200 + (int)std::max(0.f, 900.f - p->agl); }
      break;
    case OB_LAND: case OB_RTB: {
      float rad = o->radius;
      if (d2 < rad && p->onGround && p->speed < 4.f) { o->progress += dt; if (o->progress > 2.f) { o->status = 1; addMsg("LANDED SAFELY", 0xFF60FF60u); G.score += 500; } }
      else o->progress = 0;
      break;
    }
    case OB_PICKUP: case OB_DROP: {
      bool ok = d2 < o->radius && p->onGround && p->speed < 3.f && p->kind == K_HELI;
      if (ok) {
        o->progress += dt;
        if (o->progress >= o->timer) {
          o->status = 1;
          addMsg(o->type == OB_PICKUP ? "SAFELY ABOARD" : "CARGO DELIVERED", 0xFF60FF60u);
          G.score += 600;
          if (o->type == OB_PICKUP && !o->units.empty()) { Unit* s = U(o->units[0]); if (s) s->visible = false; }
        }
      } else o->progress = std::max(0.f, o->progress - dt);
      break;
    }
    case OB_ESCORT: {
      Unit* t = o->units.empty() ? nullptr : U(o->units[0]);
      if (!t || !t->alive) { M.failed = true; M.failReason = "Transport lost"; return; }
      float d = dist(p->pos, t->pos);
      if (d > 3500.f) { o->timer += dt; if (o->timer > 40.f) { M.failed = true; M.failReason = "Lost the transport"; return; } if (fmodf(o->timer, 10.f) < dt) addMsg("RETURN TO FORMATION", 0xFFFFC040u); }
      else o->timer = std::max(0.f, o->timer - dt);
      o->pos = t->pos;
      if (dist2d(t->pos, G.bases[1].pos) < 1500.f) { o->status = 1; addMsg("TRANSPORT ARRIVED", 0xFF60FF60u); G.score += 800;
        t->route = {V3(G.bases[1].pos.x + 5000, t->pos.y, G.bases[1].pos.z + 5000)}; }
      break;
    }
  }
  // next waypoint index for HUD ordering
  bool allDone = true;
  for (auto& ob : M.obj) if (ob.status == 0 && !ob.optional) allDone = false;
  if (allDone && !M.complete) { M.complete = true; addMsg("MISSION COMPLETE", 0xFF60FF60u); G.score += 500; }
}
