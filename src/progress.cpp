#include "progress.h"
#include "mp.h"
#include "models.h"
#include <cstdio>
#include <cstring>

Progress gProg; bool gProgSave = true; int gPaid = 0;
std::vector<Crystal> gCrystals; std::vector<Place> gPlaces;
static const char* const kFile = "progress.txt";
const UpgradeInfo kUpgrades[UP_COUNT] = {
  {"ENGINE", "7% more thrust: faster climbs and quicker recovery after hard turns"},
  {"WINGS", "Tighter turns: more lift and a higher G limit"},
  {"ARMOR", "20% more health"},
  {"WEAPON POWER", "20% more damage from the cannon, laser, rockets and missiles"},
  {"MISSILES", "Carry more homing missiles, and lock on 20% faster"},
  {"FLARES", "Carry 3 more flares"},
  {"ENERGY CORE", "X-77 Nova: energy recharges 25% faster"},
  {"SCANNER", "Shows crystals from further away"},
};
int upgradeCost(int level) { static const int c[UP_MAX] = {300, 800, 1600}; return level < UP_MAX ? c[level] : 0; }
int upg(int k) { return mpActive() ? 0 : gProg.up[k]; }
int fullFlares() { return 10 + 3 * upg(UP_FLARES); }
float scanRange() { return 2500.f + 2500.f * upg(UP_SCANNER); }

void progressLoad() {
  FILE* f = fopen(kFile, "r"); if (!f) return;
  char l[160]; Progress p;
  while (fgets(l, sizeof l, f)) {
    int v[UP_COUNT] = {0}; unsigned a, b, c; int t;
    if (sscanf(l, "credits %d", &t) == 1) p.credits = std::min(std::max(t, 0), 9999999);
    else if (!strncmp(l, "upgrades", 8)) { sscanf(l + 8, "%d %d %d %d %d %d %d %d", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7); for (int i = 0; i < UP_COUNT; i++) p.up[i] = std::min(std::max(v[i], 0), UP_MAX); }
    else if (sscanf(l, "island %u %d %x %x", &a, &t, &b, &c) == 4) { p.isle = a; p.isleTheme = std::min(std::max(t, 0), 2); p.crystals = b; p.places = c; }
    else if (sscanf(l, "found %d %d %d", v, v + 1, v + 2) == 3) { p.totalCrystals = v[0]; p.totalPlaces = v[1]; p.missions = v[2]; }
  }
  fclose(f); gProg = p;
}
void progressSave() {
  if (!gProgSave) return;
  // write a new file first, so a crash halfway cannot lose everything
  FILE* f = fopen("progress.new", "w"); if (!f) return;
  fprintf(f, "credits %d\nupgrades", gProg.credits); for (int v : gProg.up) fprintf(f, " %d", v);
  fprintf(f, "\nisland %u %d %x %x\nfound %d %d %d\n", gProg.isle, gProg.isleTheme, gProg.crystals, gProg.places, gProg.totalCrystals, gProg.totalPlaces, gProg.missions);
  bool ok = !ferror(f); ok = fclose(f) == 0 && ok;
  if (!ok) { remove("progress.new"); return; }
#ifdef _WIN32
  remove(kFile);                                           // Windows does not rename over an existing file
#endif
  rename("progress.new", kFile);
}
bool buyUpgrade(int k) {
  int c = upgradeCost(gProg.up[k]);
  if (gProg.up[k] >= UP_MAX || gProg.credits < c) return false;
  gProg.credits -= c; gProg.up[k]++; progressSave(); return true;
}
void earn(int n, const char* why) {
  if (n <= 0) return;
  gProg.credits += n; gPaid += n; char b[120]; snprintf(b, sizeof b, "%s   +%d CREDITS", why, n); addMsg(b, 0xFF50D8FFu);
}

// ---------------------------------------------------------------- finding things
void clearExplore() { gCrystals.clear(); gPlaces.clear(); gPaid = 0; }
static bool openAir(V3 p) {                                // room for an aircraft all round
  for (float x = -28; x <= 28; x += 14) for (float z = -28; z <= 28; z += 14) for (float y = -14; y <= 14; y += 14) if (gWorld.solidAt(p + V3(x, y, z))) return false;
  return true;
}
static bool put(V3 p) { if (!openAir(p)) return false; for (auto& c : gCrystals) if (dist(c.pos, p) < 250.f) return false; gCrystals.push_back({p, false}); return true; }
static bool putInCanyon(Rng& r, const Canyon& c, float s) {
  V3 f = c.dir(s), p = c.at(s) + V3(-f.z, 0, f.x) * (r.range(-0.45f, 0.45f) * std::min(c.halfWidth(s), 300.f));
  p.y = std::max(gWorld.heightAt(p.x, p.z), 0.f) + r.range(32, 80); return put(p);
}
void placeExplore(uint32_t seed) {
  clearExplore();
  Rng r(seed * 13 + 5); World& w = gWorld;
  static const char* kCave[] = {"ECHO CAVE", "BLUE HOLLOW", "THE THROAT", "LANTERN CAVE", "DRAGON'S HALL", "THE NEEDLE", "WHISPER TUNNEL", "OLD MAN'S JAW", "STARLIGHT CAVE", "THE LONG DARK", "SHARD HALL", "RAVEN CAVE"};
  static const char* kArch[] = {"SKY BRIDGE", "GIANT'S STEP", "THE GATEWAY", "BROKEN RING", "EAGLE ARCH", "STONE RIBBON", "THE KEYHOLE", "WINDY SPAN", "TWIN ARCH", "HERMIT'S BRIDGE"};
  int a = r.irange(0, 11), b = r.irange(0, 9);
  for (int i = 0; i < (int)w.canyons.size(); i++) gPlaces.push_back({w.canyons[i].name, w.canyons[i].at(0), 0, i, false});
  for (int i = 0; i < (int)w.caves.size(); i++) {
    auto& v = w.caves[i]; V3 m = v.c[v.ns / 2];
    gPlaces.push_back({v.arch ? kArch[b++ % 10] : kCave[a++ % 12], m, v.arch ? 2 : 1, i, false});
    m.y = std::max(w.heightAt(m.x, m.z), 0.f) + (v.arch ? 65.f : 45.f); put(m);
  }
  std::vector<V3> peaks;
  for (int k = 0; k < 4; k++) {                            // the highest spots, well apart
    V3 best; best.y = 60;
    for (int t = 0; t < 1500; t++) {
      V3 p(r.range(-17000, 17000), 0, r.range(-17000, 17000)); p.y = w.heightAt(p.x, p.z);
      bool far = p.y > best.y; for (auto& q : peaks) if (dist2d(q, p) < 3500.f) far = false;
      if (far) best = p;
    }
    if (best.y <= 60) break;
    peaks.push_back(best); put(best + V3(0, 50, 0));
  }
  if (!peaks.empty()) gPlaces.push_back({"HIGHEST PEAK", peaks[0], 3, 0, false});
  if (!w.canyons.empty()) for (int t = 0; t < 300 && gCrystals.size() < 24; t++) { auto& c = w.canyons[t % w.canyons.size()]; putInCanyon(r, c, r.range(900, c.length() - 900)); }
  if (gCrystals.size() > 24) gCrystals.resize(24);
  if (gPlaces.size() > 32) gPlaces.resize(32);
  if (gProg.isle == seed) {
    for (size_t i = 0; i < gCrystals.size(); i++) gCrystals[i].got = gProg.crystals >> i & 1;
    for (size_t i = 0; i < gPlaces.size(); i++) gPlaces[i].got = gProg.places >> i & 1;
  }
}
void rememberIsland(uint32_t seed, int theme) {
  if (gProg.isle != seed || gProg.isleTheme != theme) { gProg.isle = seed; gProg.isleTheme = theme; gProg.crystals = gProg.places = 0; }
  progressSave();
}
void placeHunt(uint32_t seed, int ci, int n) {
  clearExplore(); Rng r(seed + 41); const Canyon& c = gWorld.canyons[ci];
  for (int i = 0; i < n; i++) for (int t = 0; t < 40; t++) if (putInCanyon(r, c, 1000.f + (c.length() - 2000.f) * (i + r.range(0.15f, 0.85f)) / n)) break;
}
int crystalsLeft(V3 from, V3& nearest) {
  int n = 0; float b = 1e12f;
  for (auto& c : gCrystals) if (!c.got) { n++; float d = dist(c.pos, from); if (d < b) { b = d; nearest = c.pos; } }
  return n;
}
static bool discovered(const Place& q, const Unit& u) {
  if (q.kind == 0) { float s, d; const Canyon* c = gWorld.nearestCanyon(u.pos, s, d); return c == &gWorld.canyons[q.idx] && fabsf(d) < c->halfWidth(s) && s > 900.f && s < c->length() - 900.f && u.pos.y < 280.f; }
  if (q.kind == 3) return dist2d(q.pos, u.pos) < 600.f && u.agl < 400.f;
  const Cave& v = gWorld.caves[q.idx]; float b, t, in;
  if (u.pos.x < v.x0 || u.pos.x > v.x1 || u.pos.z < v.z0 || u.pos.z > v.z1 || !gWorld.roofAt(u.pos.x, u.pos.z, b, t, &in) || u.pos.y > b) return false;
  return in > (v.arch ? 10.f : (v.s1 - v.s0) * 0.35f);     // well inside, not just the mouth
}
static int missionPay(int type) {
  switch (type) {
    case MT_STRIKE: return 250; case MT_CAS: return 300; case MT_INSERT: return 350; case MT_ESCORT: case MT_RECON: case MT_RESCUE: case MT_HUNT: return 400;
    case MT_INTERCEPT: case MT_CHASE: return 500; case MT_NEST: case MT_CANRESCUE: return 600; case MT_DRONES: return 300; default: return 0;
  }
}
void progressStep(float) {
  if (mpActive()) return;
  Mission& M = G.mission; static uint32_t paidFor = 0;
  if (M.type != MT_FREE && !M.complete && !M.failed) paidFor = 0;
  if (M.type != MT_FREE && (M.complete || M.failed) && !paidFor) {
    paidFor = 1; int n = M.complete ? missionPay(M.type) : 0;
    if (M.type == MT_DRONES) n += 120 * std::max(0, G.wave - (M.complete || G.waveT >= 0 ? 0 : 1));   // every beaten wave counts
    if (M.complete) gProg.missions++;
    earn(n, M.complete ? "MISSION REWARD" : "WAVES BEATEN"); progressSave();
  }
  Unit* u = playerUnit(); if (!u) return;
  bool free = M.type == MT_FREE;
  for (size_t i = 0; i < gCrystals.size(); i++) {
    Crystal& c = gCrystals[i]; if (c.got || dist(c.pos, u->pos) > 48.f) continue;
    c.got = true; gProg.totalCrystals++; if (free) gProg.crystals |= 1u << i;
    V3 q; int left = crystalsLeft(u->pos, q); char b[64]; snprintf(b, sizeof b, "CRYSTAL %d OF %d", (int)gCrystals.size() - left, (int)gCrystals.size());
    for (int k = 0; k < 24; k++) { Rng r(k * 31 + i); energyGlow(c.pos, u->vel * 0.5f + V3(r.range(-30, 30), r.range(-30, 30), r.range(-30, 30)), 2.f, 0.7f); }
    playSound(2, u->pos, 0.7f); earn(40, b);
    if (free && !left) earn(500, "EVERY CRYSTAL ON THE ISLAND");
    progressSave();
  }
  if (!free) return;
  for (size_t i = 0; i < gPlaces.size(); i++) {
    Place& q = gPlaces[i]; if (q.got || !discovered(q, *u)) continue;
    static const int pay[4] = {50, 100, 60, 60};
    q.got = true; gProg.places |= 1u << i; gProg.totalPlaces++;
    playSound(3, u->pos, 0.3f); earn(pay[q.kind], ("DISCOVERED: " + q.name).c_str());
    bool all = true; for (auto& p : gPlaces) all = all && p.got;
    if (all) earn(500, "EVERY PLACE ON THE ISLAND");
    progressSave();
  }
}

// a slowly turning golden crystal, called while models are being drawn
void drawCrystals(V3 cam, float time) {
  static Mesh m;
  if (!m.vao) {
    MB b; b.color(V3(1.0f, 0.62f, 0.10f), 0.7f, 0.9f);
    V3 top(0, 11, 0), bot(0, -11, 0);
    for (int i = 0; i < 6; i++) {
      float a = i * PI / 3, c = a + PI / 3; V3 p(cosf(a) * 5, 0, sinf(a) * 5), q(cosf(c) * 5, 0, sinf(c) * 5), n(cosf(a + PI / 6), 0.4f, sinf(a + PI / 6)), d(n.x, -0.4f, n.z);
      b.triN(top, p, q, n, n, n); b.triN(bot, p, q, d, d, d);
    }
    m.upload(b.v, b.idx);
  }
  for (size_t i = 0; i < gCrystals.size(); i++) if (!gCrystals[i].got && dist(gCrystals[i].pos, cam) < 6000.f)
    drawMeshRel(m, gCrystals[i].pos + V3(0, 2.f * sinf(time * 1.5f + i), 0) - cam, qaxis(V3(0, 1, 0), time * 1.2f + i), V3(1, 1, 1), 1.f, 1.1f + 0.4f * sinf(time * 3.f + i));
}
