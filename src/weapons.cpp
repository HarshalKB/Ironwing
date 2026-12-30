// Arcade weapons for the target ranges: cannon, rockets, homing missiles, bombs
#include "sim.h"
#include "progress.h"
#include "mp.h"
#include <algorithm>
#include <cstdio>

static int sRocketSide = 1;

const char* weaponName(int w) {
  switch (w) {
    case W_GUN: return "CANNON";
    case W_SRAAM: return "HOMING";
    case W_ROCKET: return "ROCKETS";
    case W_BOMB: return "BOMBS";
    default: return "-";
  }
}

void initWeapons() {
  auto load = [](int m, int gun, int homing, int rockets, int bombs) {
    gDefs[m].ammo[W_GUN] = gun; gDefs[m].ammo[W_SRAAM] = homing; gDefs[m].ammo[W_ROCKET] = rockets; gDefs[m].ammo[W_BOMB] = bombs;
  };
  load(M_F16, 600, 6, 38, 6);
  load(M_F22, 600, 8, 0, 4);
  load(M_NOVA, 1, 6, 0, 0);   // the "cannon" is the laser: energy, not rounds
  load(M_A10, 1200, 4, 38, 10);
  load(M_AH64, 900, 6, 76, 0);
  load(M_UH60, 600, 0, 38, 0);
  auto target = [](int m, const char* n, UKind k, float hp, float r) { gDefs[m].name = n; gDefs[m].kind = k; gDefs[m].hp = hp; gDefs[m].radius = r; };
  target(M_TANK, "Target tank", K_TANK, 120, 6);
  target(M_TRUCK, "Target truck", K_TRUCK, 50, 6);
  target(M_APC, "Target carrier", K_APC, 80, 6);
  target(M_FUELTANK, "Drone generator", K_STRUCT, 200, 9);
  gDefs[M_FLANKER].name = "Target drone";
}

int fullAmmo(int type, int w) { 
  if (w != W_SRAAM || !gDefs[type].playable) return gDefs[type].ammo[w];
  if (dronesOut()) return 50 + 10 * upg(UP_MISSILES);
  return gDefs[type].ammo[w] ? gDefs[type].ammo[w] + 2 * upg(UP_MISSILES) : 0;
}

static V3 aimPoint(const Unit& t) { return isAircraft(t) ? t.pos : t.pos + V3(0, 1.5f, 0); }
static bool validTarget(const Unit& t) { return t.alive && t.team == T_ENEMY; }

static void hurtTarget(int id, float dmg) {
  Unit* t = U(id);
  if (!t || !validTarget(*t)) return;
  if (mpPlayerOf(id) >= 0) { mpHitUnit(id, dmg); return; }   // their computer takes the damage
  dmg *= 1.f + 0.2f * upg(UP_GUNS);
  damageUnit(id, dmg, G.player);
  if (!U(id)->alive) { G.kills++; G.score += 100; addMsg("TARGET DESTROYED", 0xFF60FF60u); }
}

static void blast(V3 pos, float radius, float dmg) {
  explode(pos, radius * 0.6f, 0, G.player, T_FRIEND, 1.f);
  for (int i = 0; i < (int)G.units.size(); i++) {
    Unit& t = G.units[i];
    if (!validTarget(t)) continue;
    float d = dist(aimPoint(t), pos), reach = radius + t.radius;
    if (d < reach) hurtTarget(i, dmg * (1.f - 0.7f * d / reach));
  }
}

// In battles nobody can be hurt on the ground, so nobody can shoot from there either
static bool lockedOnGround(const Unit& u) {
  if (!mpActive() || !u.onGround) return false;
  addMsg("WEAPONS WORK ONCE YOU ARE IN THE AIR", 0xFF40C0FFu);
  return true;
}

bool playerFireGun() {
  Unit* u = playerUnit();
  if (!u || u->gunCool > 0 || u->ammo[W_GUN] <= 0) return false;
  if (lockedOnGround(*u)) { u->gunCool = 1.5f; return false; }
  u->gunCool = 0.07f;
  u->ammo[W_GUN]--;
  Rng r((uint64_t)(G.time * 100000) + u->ammo[W_GUN]);
  V3 nose = qfwd(u->q);
  if (!mpActive()) {                                       // aim assist: shots bend onto a flying target near the sights
    float best = cosf(3.f * DEG);
    for (auto& t : G.units) if (validTarget(t) && isAircraft(t) && dist(t.pos, u->pos) < 1500.f) {
      V3 to = norm(gunAim(*u, t) - u->pos); float a = dot(to, qfwd(u->q));
      if (a > best) { best = a; nose = to; }
    }
  }
  V3 dir = norm(nose + qright(u->q) * r.range(-0.004f, 0.004f) + qup(u->q) * r.range(-0.004f, 0.004f));
  Proj p;
  p.alive = true; p.kind = PK_BULLET; p.wt = W_GUN;
  p.pos = p.prev = u->pos + qrot(u->q, gModels[u->type].muzzle);
  p.vel = u->vel + dir * 900.f;
  p.life = 2.2f; p.dmg = 12.f; p.owner = u->id;
  p.tracer = u->ammo[W_GUN] % 2 == 0;
  if (mpActive()) p.dmg = 6.f;
  G.projs.push_back(p);
  playSound(2, p.pos, 0.2f);
  return true;
}

bool playerFireWeapon() {
  Unit* u = playerUnit();
  if (!u || u->msCool > 0) return false;
  if (lockedOnGround(*u)) { u->msCool = 1.f; return false; }
  int w = G.weapon;
  if (u->ammo[w] <= 0) { addMsg(std::string("OUT OF ") + weaponName(w), 0xFF40C0FFu); u->msCool = 0.5f; return false; }
  if (u->onGround && w == W_BOMB) { addMsg("TAKE OFF BEFORE DROPPING BOMBS", 0xFF40C0FFu); u->msCool = 0.5f; return false; }
  u->ammo[w]--;
  Proj p;
  p.alive = true; p.wt = (WType)w; p.owner = u->id;
  sRocketSide = -sRocketSide;
  V3 off((float)sRocketSide * 2.2f, -1.2f, -1.f);
  p.pos = p.prev = u->pos + qrot(u->q, off);
  V3 fwd = qfwd(u->q);
  if (w == W_ROCKET) {
    p.kind = PK_ROCKET; p.vel = u->vel + fwd * 120.f; p.life = 7.f; p.dmg = 100.f; p.blast = 16.f; u->msCool = 0.18f;
  } else if (w == W_SRAAM) {
    p.kind = PK_MISSILE; p.vel = u->vel + fwd * 60.f; p.life = 12.f; p.dmg = 180.f; p.blast = 18.f; u->msCool = 0.8f;
    p.target = G.locked ? G.target : -1;
  } else {
    p.kind = PK_BOMB; p.vel = u->vel - qup(u->q) * 3.f; p.life = 60.f; p.dmg = 320.f; p.blast = 45.f; u->msCool = 0.5f;
  }
  p.q = qlook(fwd);
  if (mpActive()) { p.dmg = w == W_SRAAM ? 75.f : (w == W_ROCKET ? 50.f : 160.f); mpFired(p); }   // battles need more than one good hit
  G.projs.push_back(p);
  playSound(3, p.pos, 0.25f);
  return true;
}

void playerCycleWeapon() {
  Unit* u = playerUnit();
  if (!u) return;
  const int order[3] = {W_SRAAM, W_ROCKET, W_BOMB};
  int cur = 0;
  for (int i = 0; i < 3; i++) if (order[i] == G.weapon) cur = i;
  for (int k = 1; k <= 3; k++) {
    int w = order[(cur + k) % 3];
    if (fullAmmo(u->type, w) > 0) { G.weapon = w; G.locked = false; G.lockT = 0; addMsg(std::string("SELECTED: ") + weaponName(w)); return; }
  }
}

void playerCycleTarget(bool nearest) {
  Unit* u = playerUnit();
  if (!u) return;
  std::vector<std::pair<float, int>> list;
  for (auto& t : G.units) if (validTarget(t) && dist(t.pos, u->pos) < 15000.f) list.push_back({dist(t.pos, u->pos), t.id});
  if (list.empty()) { G.target = -1; addMsg("NO TARGETS IN RANGE"); return; }
  std::sort(list.begin(), list.end());
  size_t next = 0;
  if (!nearest) for (size_t i = 0; i < list.size(); i++) if (list[i].second == G.target) next = (i + 1) % list.size();
  G.target = list[next].second;
  G.locked = false; G.lockT = 0;
}

bool computeBombImpact(const Unit& u, V3& impact, float* tof) {
  V3 p = u.pos, v = u.vel - qup(u.q) * 3.f;
  const float h = 0.05f;
  for (int i = 0; i < 800; i++) {
    v += V3(0, -9.81f, 0) * h;
    v = v * (1.f - 0.02f * h);
    p += v * h;
    if (gWorld.solidAt(p)) { impact = p; if (tof) *tof = i * h; return true; }
  }
  return false;
}

// keep a sensible target selected and build up the homing lock
static void updateTargeting(Unit& u, float dt) {
  if (fullAmmo(u.type, G.weapon) == 0) playerCycleWeapon();
  Unit* t = U(G.target);
  if (t && (!validTarget(*t) || dist(t->pos, u.pos) > 16000.f)) { G.target = -1; t = nullptr; }
  bool drones = dronesOut();
  if (!t) {
    float best = drones ? -9.f : 0.75f;   // cosine: only pick things roughly ahead; drones: also near ones anywhere
    for (auto& c : G.units) {
      if (!validTarget(c) || dist(c.pos, u.pos) > 8000.f) continue;
      float a = dot(norm(c.pos - u.pos), qfwd(u.q)) - (drones ? dist(c.pos, u.pos) / 2000.f : 0.f);
      if (a > best) { best = a; G.target = c.id; }
    }
    t = U(G.target);
  }
  bool inCone = t && G.weapon == W_SRAAM && dist(t->pos, u.pos) < 5000.f && dot(norm(aimPoint(*t) - u.pos), qfwd(u.q)) > (drones ? 0.85f : 0.93f);
  G.lockT = inCone ? G.lockT + dt : 0.f;
  G.locked = G.lockT > (drones ? 0.5f : 0.8f) * (1.f - 0.2f * upg(UP_MISSILES));
}

// ---------------------------------------------------------------- X-77 Nova: laser, shield and boost share one energy store
bool hasPowers(int type) { return type == M_NOVA; }
void energyGlow(V3 pos, V3 vel, float size, float life) {
  float c0[4] = {0.5f, 1.6f, 3.0f, 0.9f}, c1[4] = {0.05f, 0.15f, 0.9f, 0};
  spawnParticle(pos, vel, size, size * 0.5f, life, c0, c1, 1, 1.f, 0.f);
}
void playerToggleShield() {
  Unit* u = playerUnit();
  if (!u || !hasPowers(u->type)) return;
  if (!u->shieldOn && G.shieldWait > 0) { addMsg("SHIELD IS RESTARTING", 0xFF40C0FFu); return; }
  if (!u->shieldOn && G.energy < 15.f) { addMsg("NOT ENOUGH ENERGY FOR THE SHIELD", 0xFF40C0FFu); return; }
  u->shieldOn = !u->shieldOn;
  addMsg(u->shieldOn ? "SHIELD UP" : "SHIELD DOWN", 0xFFFFE070u);
}
int laserTrace(const Unit& s, bool remote, V3& end) {
  float range = mpActive() ? 2200.f : 3500.f;
  V3 a = s.pos + qrot(s.q, gModels[s.type].muzzle), dir = qfwd(s.q);
  int hit = -1; float best = 1e9f, L = range;
  for (auto& t : G.units) {                                // the beam bends slightly onto a target near the sights
    if (t.id == s.id || (remote ? !t.alive || !isAircraft(t) : !validTarget(t))) continue;
    V3 d = aimPoint(t) - a; float l = len(d);
    if (l > range || l < 1.f) continue;
    float ang = acosf(clampf(dot(d / l, dir), -1.f, 1.f)) - atanf(t.radius * 0.6f / l);
    if (ang < (isDrone(t) ? 3.f : 1.4f) * DEG && ang < best) { best = ang; hit = t.id; }
  }
  if (hit >= 0) { V3 d = aimPoint(G.units[hit]) - a; L = len(d); dir = d / L; }
  float stop = hit >= 0 ? L - G.units[hit].radius : L;
  for (float d = 10.f; d < stop; d += 12.f) { V3 p = a + dir * d; if (gWorld.solidAt(p)) { hit = -1; L = d; break; } }
  end = a + dir * L;
  return hit;
}
static void stepPowers(Unit& u, float dt, bool trigger) {
  G.energyWait -= dt; G.shieldWait -= dt; G.laserT -= dt;
  u.beamOn = false;
  if (!hasPowers(u.type)) { u.shieldOn = u.boosting = false; return; }
  bool was = u.boosting; static bool spent = false;       // ran dry: let go of the key before boosting again
  if (!G.boostKey) spent = false; else if (was && G.energy <= 0) spent = true;
  u.boosting = G.boostKey && !spent && !u.onGround && !u.wantLift && u.fuel > 0 && G.energy > (was ? 0.f : 12.f);
  if (u.boosting) { if (!was) playSound(3, u.pos, 0.5f); G.energy -= 20.f * dt; G.energyWait = 1.f; }
  static bool firing = false;                              // once empty, wait for a little charge instead of flickering
  firing = trigger && G.energy > (firing ? 0.f : 15.f);
  if (firing && lockedOnGround(u)) firing = false;
  if (firing) {
    G.energy -= 16.f * dt; G.energyWait = 0.8f;
    int hit = laserTrace(u, false, u.beamEnd);
    u.beamOn = true;
    if (G.laserT <= 0) {                                   // damage ten times a second
      G.laserT = 0.1f;
      if (hit >= 0) hurtTarget(hit, mpActive() ? 4.5f : 15.f);
      if (hit >= 0 || u.beamEnd.y < gWorld.groundAt(u.beamEnd.x, u.beamEnd.z) + 15.f) {
        for (int k = 0; k < 3; k++) { Rng r((uint64_t)(G.time * 9000) + k); energyGlow(u.beamEnd, V3(r.range(-14, 14), r.range(-2, 18), r.range(-14, 14)), 1.0f, 0.35f); }
        smokePuff(u.beamEnd, V3(0, 4, 0), 1.2f, 1.2f, 0.15f, 0.4f);
      }
    }
  }
  if (u.shieldOn) { G.energy -= 9.f * dt; G.energyWait = std::max(G.energyWait, 0.5f); }
  if (G.energyWait <= 0) G.energy += (u.onGround ? 40.f : 13.f) * (1.f + 0.25f * upg(UP_ENERGY)) * dt;
  G.energy = clampf(G.energy, 0.f, 100.f);
  if (u.shieldOn && G.energy <= 0) { u.shieldOn = false; G.shieldWait = 4.f; addMsg("SHIELD OUT OF ENERGY", 0xFF40C0FFu); }
}

void warGlow(V3 pos, float size, float life) {
  float c0[4] = {3.4f, 0.5f, 0.25f, 1.f}, c1[4] = {0.9f, 0.05f, 0.02f, 0};
  spawnParticle(pos, V3(), size, 0, life, c0, c1, 1);
}
void flareBurst(const Unit& u) {
  for (int k = 0; k < 6; k++) {
    float c0[4] = {4.f, 3.2f, 1.8f, 1.f}, c1[4] = {1.f, 0.4f, 0.1f, 0};
    V3 out = qright(u.q) * ((k & 1 ? 1.f : -1.f) * (12.f + 5.f * k)) - qup(u.q) * 14.f;
    spawnParticle(u.pos, u.vel * 0.7f + out, 1.4f, 0.4f, 2.4f, c0, c1, 1, 0.8f, -9.f);
  }
}
void playerFlare() {
  if (mpActive()) { mpPlayerFlare(); return; }
  Unit* u = playerUnit();
  if (!u || !dronesOut() || u->onGround || G.flareCool > 0) return;
  if (G.flares <= 0) { addMsg("OUT OF FLARES", 0xFF40C0FFu); return; }
  G.flares--; G.flareCool = 0.7f;
  flareBurst(*u);
  Rng r((uint64_t)(G.time * 7919) + G.flares);
  for (auto& p : G.projs) if (p.alive && p.hostile && p.target == u->id && dist(p.pos, u->pos) < 3500.f && r.chance(0.65f)) { p.target = -1; addMsg("FLARES FOOLED THE MISSILE", 0xFF60FF60u); }
}

static int shooterUnit(const Proj& p) { return p.shooter >= 0 && p.shooter < MP_MAX ? mpPlayers()[p.shooter].unit : -1; }

void updateWeapons(float dt, bool trigger) {
  Unit* u = playerUnit();
  G.flareCool -= dt;
  if (u) {
    u->gunCool -= dt; u->msCool -= dt;
    updateTargeting(*u, dt);
    stepPowers(*u, dt, trigger);
    if (trigger && !hasPowers(u->type)) playerFireGun();
  }
  for (auto& p : G.projs) {
    if (!p.alive) continue;
    p.age += dt;
    p.prev = p.pos;
    if (p.kind == PK_BULLET) {
      if (!p.hostile) p.vel += V3(0, -9.81f * dt, 0);
    } else if (p.kind == PK_ROCKET) {
      float s = len(p.vel);
      p.vel = norm(p.vel) * std::min(s + 500.f * dt, 550.f);
    } else if (p.kind == PK_MISSILE) {
      float top = 520.f, agile = mpActive() ? 2.2f : 4.f;
      if (p.hostile) { bool heli = u && u->kind == K_HELI; top = heli ? 230.f : 430.f; agile = 1.5f; }   // can be out-turned
      float s = std::min(len(p.vel) + 260.f * dt, top);
      V3 dir = norm(p.vel);
      Unit* t = U(p.target);
      if (t && (p.remote ? t->alive : (p.hostile ? t->alive && !t->onGround : validTarget(*t))) && p.age > 0.25f) dir = norm(dir + (norm(aimPoint(*t) - p.pos) - dir) * std::min(1.f, agile * dt));
      p.vel = dir * s;
    } else {
      p.vel += V3(0, -9.81f * dt, 0);
      p.vel = p.vel * (1.f - 0.02f * dt);
    }
    p.pos += p.vel * dt;
    p.q = qlook(norm(p.vel));
    // hit a target? (closest point on this frame's path)
    V3 seg = p.pos - p.prev;
    for (int i = 0; i < (int)G.units.size(); i++) {
      Unit& t = G.units[i];
      if (p.hostile ? i != G.player || !t.alive || t.onGround : p.remote ? !t.alive || i == shooterUnit(p) || !isAircraft(t) : !validTarget(t)) continue;
      V3 c = aimPoint(t);
      float k = sat(dot(c - p.prev, seg) / std::max(len2(seg), 0.001f));
      V3 q = p.prev + seg * k;
      float reach = p.hostile && p.kind == PK_BULLET ? t.radius * 0.6f : t.radius + (p.kind == PK_MISSILE ? 6.f : (isDrone(t) ? 4.f : 0.f));
      if (dist(q, c) > reach) continue;
      p.alive = false;
      if (p.hostile) {
        if (p.kind == PK_BULLET) warGlow(q, 1.5f, 0.25f); else explode(q, p.blast * 0.6f, 0, -1, T_ENEMY, 1.f);
        damageUnit(i, p.dmg, p.owner); playSound(2, q, 0.8f);
        if (!t.shieldOn) G.hurt = std::min(1.f, std::max(G.hurt, 0.35f));   // every hit is felt
      }
      else if (p.remote) { if (p.kind == PK_BULLET) fireGlow(q, V3(), 1.2f, 0.2f); else explode(q, p.blast * 0.6f, 0, -1, T_NEUTRAL, 1.f); }
      else if (p.kind == PK_BULLET) { hurtTarget(i, p.dmg); fireGlow(q, V3(), 1.2f, 0.2f); }
      else blast(q, p.blast, p.dmg);
      break;
    }
    if (!p.alive) continue;
    if (gWorld.solidAt(p.pos)) {
      p.alive = false;
      float gh = gWorld.floorAt(p.pos); V3 hit = p.pos.y < gh ? V3(p.pos.x, gh + 0.5f, p.pos.z) : p.prev;
      if (p.kind == PK_BULLET) smokePuff(hit, V3(0, 3, 0), 0.8f, 0.8f, 0.3f, 0.5f);
      else if (p.remote || p.hostile) explode(hit, p.blast * 0.6f, 0, -1, T_NEUTRAL, 1.f);
      else blast(hit, p.blast, p.dmg);
      continue;
    }
    if (p.age > p.life) { p.alive = false; continue; }
    // trails
    if (p.kind == PK_BULLET && p.tracer && p.age > 0.03f) {
      if (p.hostile) for (int k = 0; k < 4; k++) warGlow(p.prev + seg * (k / 4.f), 0.6f, 0.05f);
      else for (int k = 0; k < 3; k++) fireGlow(p.prev + seg * (k / 3.f), V3(), 0.35f, 0.03f);
    } else if (p.kind == PK_ROCKET || p.kind == PK_MISSILE) {
      fireGlow(p.pos - norm(p.vel) * 1.5f, V3(), 1.0f, 0.08f);
      smokePuff(p.prev, V3(), 0.7f, 1.6f, 0.65f, 0.4f);
    }
  }
  G.projs.erase(std::remove_if(G.projs.begin(), G.projs.end(), [](const Proj& p) { return !p.alive; }), G.projs.end());
}
