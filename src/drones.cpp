// Drone attack: waves of drones that hunt the player, shoot back and dodge
#include "sim.h"
#include "mp.h"
#include <algorithm>
#include <cstdio>

static const int kWaves[][2] = {{2, 0}, {3, 0}, {3, 1}, {4, 1}, {4, 2}};   // light, heavy
static const int NWAVES = sizeof kWaves / sizeof kWaves[0];
static const float kBreak = 25.f;                          // seconds between waves
static const float kBolt = 650.f;                          // speed of their shots
static Rng sR(1);
static float sMissileWait = 0;                             // shared by all drones: one missile at a time

bool isDrone(const Unit& u) { return u.type == M_DRONE || u.type == M_DRONE2; }
int droneWaves() { return NWAVES; }

void startDrones(uint32_t seed) { sR = Rng(seed + 5); sMissileWait = 0; G.wave = 0; G.waveT = 6.f; }

static void spawnWave(int n) {
  Unit* p = playerUnit(); if (!p) return;
  V3 at = p->pos, f = qfwd(p->q);                          // copies: spawning moves the unit list
  bool slow = p->kind == K_HELI;
  float dir = atan2f(f.x, -f.z) + sR.range(-0.9f, 0.9f), far = slow ? 2000.f : 3800.f;
  int light = kWaves[n][0], total = light + kWaves[n][1];
  for (int i = 0; i < total; i++) {
    float a = dir + (i - (total - 1) * 0.5f) * 0.12f, d = far + sR.range(-200, 200);
    V3 c(at.x + sinf(a) * d, 0, at.z - cosf(a) * d);
    c.y = std::max(std::max(gWorld.coverAt(c.x, c.z), 0.f) + 300.f, at.y + sR.range(0, 250));
    int id = spawnUnit(i < light ? M_DRONE : M_DRONE2, T_ENEMY, c, 0, AI_ENGAGE, true);
    Unit& u = G.units[id];
    u.q = qlook(norm(at - c)); u.speed = gDefs[u.type].speed * (slow ? 0.5f : 1.f); u.vel = qfwd(u.q) * u.speed;
    u.home = c; u.fireTimer = sR.range(0.5f, 2.f); u.loiterT = sR.range(4, 9); u.aiTimer = 0; u.evadeTimer = i * 3.f; u.tag = 0;
  }
}

// Objective tracking. Returns true once every wave is beaten.
bool updateWaves(Objective& o, float dt) {
  Unit* p = playerUnit(); if (!p) return false;
  sMissileWait -= dt;
  int left = 0; float best = 1e12f; char b[96];
  for (auto& u : G.units) if (u.alive && isDrone(u)) { left++; float d = u.id == G.target ? 0.f : dist(u.pos, p->pos); if (d < best) { best = d; o.pos = u.pos; } }
  if (G.waveT < 0) {                                       // fighting
    if (left) { 
      bool empty = p->ammo[W_GUN] <= 0;
      for (int w : {W_SRAAM, W_ROCKET}) empty = empty && p->ammo[w] <= 0;
      if (empty) snprintf(b, sizeof b, "Out of ammunition: land at an airbase to rearm, the drones will wait (%d left)", left);
      else snprintf(b, sizeof b, "Wave %d of %d: shoot down the drones (%d left)", G.wave, NWAVES, left);
      o.text = b; return false;
    }
    G.score += 200 * G.wave;
    if (G.wave >= NWAVES) { addMsg("ALL DRONES DESTROYED", 0xFF60FF60u); return true; }
    if (p->hp < p->maxHp) { p->hp = std::min(p->maxHp, p->hp + p->maxHp * 0.25f); addMsg("WAVE CLEARED - SOME DAMAGE REPAIRED", 0xFF60FF60u); }
    else addMsg("WAVE CLEARED", 0xFF60FF60u);
    G.waveT = kBreak;
  }
  o.pos = G.bases[0].pos;
  bool flying = !p->onGround && p->agl > 40.f;             // the next wave waits while the player is on the ground
  if (flying) G.waveT -= dt;
  if (!flying) snprintf(b, sizeof b, G.wave ? "Take off when ready: wave %d of %d comes next" : "Take off: wave %d of %d is on its way", G.wave + 1, NWAVES);
  else snprintf(b, sizeof b, G.wave ? "Wave %d of %d in %d s. Land at an airbase to repair and rearm; the drones will wait" : "Wave %d of %d in %d s", G.wave + 1, NWAVES, (int)ceilf(std::max(0.f, G.waveT)));
  o.text = b;
  if (G.waveT <= 0) {
    G.waveT = -1.f; spawnWave(G.wave++);
    snprintf(b, sizeof b, G.wave == NWAVES ? "LAST WAVE - DRONES ATTACKING" : "WAVE %d - DRONES ATTACKING", G.wave); addMsg(b, 0xFF5050FFu);
  }
  return false;
}

static void shot(const Unit& u, V3 dir, bool missile) {
  Proj s; s.alive = true; s.hostile = true; s.owner = u.id; s.team = T_ENEMY;
  s.pos = s.prev = u.pos + qrot(u.q, gModels[u.type].muzzle); s.q = qlook(dir);
  if (missile) { s.kind = PK_MISSILE; s.wt = W_SRAAM; s.vel = u.vel + dir * 40.f; s.life = 11.f; s.dmg = 40.f; s.blast = 16.f; s.target = G.player; }
  else { s.kind = PK_BULLET; s.vel = dir * kBolt; s.life = 1.9f; s.dmg = 4.f; s.tracer = true; }
  G.projs.push_back(s);
  playSound(missile ? 3 : 2, s.pos, missile ? 0.35f : 0.25f);
}

void stepDrone(Unit& u, float dt) {
  Unit* p = playerUnit();
  bool heavy = u.type == M_DRONE2, hunt = p && !p->onGround && !G.mission.complete, slow = p && p->kind == K_HELI;
  float level = sat((G.wave - 1) / 4.f);                   // later waves aim and turn better
  V3 fwd = qfwd(u.q), at = p ? p->pos : u.home, want;
  float d = dist(at, u.pos), t = (float)G.time;
  u.fireTimer -= dt; u.loiterT -= dt; u.reload -= dt; u.evadeTimer -= dt;
  V3 pf = p ? qfwd(p->q) : fwd; pf.y *= 0.3f; pf = norm(pf);
  bool front = dot(u.pos - at, pf) > 0;                    // where the player can see it
  bool tail = p && dot(fwd, pf) > 0.5f && !front;
  // slower than the player's jet in every part of the fight except when flying past
  float V = slow ? 48.f + 8.f * level : (p && p->type == M_A10 ? 125.f : 165.f) + 20.f * level;
  if (d > 1800.f) V = slow ? 110.f : 280.f;                // far away: come back
  static V3 lastV, acc; static double lastT = -1;         // how the player is turning, so they can lead a turn
  if (p && G.time != lastT) { float e = (float)(G.time - lastT); if (e > 0 && e < 0.2f) { V3 a = (p->vel - lastV) / e; if (len(a) > 120.f) a = norm(a) * 120.f; acc = acc + (a - acc) * sat(e * 4.f); } else acc = V3(); lastV = p->vel; lastT = G.time; }
  float lead = d / kBolt;
  V3 aim = at + (p ? p->vel * lead + acc * (0.5f * lead * lead) : V3()), toAim = norm(aim - u.pos);
  // A jet manages about 0.4 radians per second in a hard turn: the drones must stay below that
  float turn = slow ? 0.45f + 0.1f * level : (p && p->type == M_A10 ? 0.24f : 0.28f) + 0.07f * level;
  if (heavy) turn *= 0.8f;
  if (!hunt) {                                             // circle overhead until the player flies again
    V3 r = u.pos - at; r.y = 0; r = norm(r);
    want = norm(V3(-r.z, 0, r.x) + r * clampf((1300.f - d) * 0.002f, -0.8f, 0.8f) + V3(0, clampf((at.y + 500.f - u.pos.y) * 0.003f, -0.4f, 0.4f), 0));
    u.salvos = 0;
  } else if (u.tag != 1) {                                 // between attacks: pass the player and fly on in front, where it can be shot
    float R = slow ? 450.f : 900.f, side = (u.id & 1 ? 1.f : -1.f) * (0.25f + 0.12f * (u.id % 3));
    V3 spot = at + pf * R + V3(-pf.z, 0, pf.x) * (side * R) + V3(0, 30.f + 25.f * (u.id % 3), 0);
    if (!front || d < R * 0.45f) { want = norm(spot - u.pos); V = std::max(V, slow ? p->speed + 40.f : clampf(p->speed + 70.f, 200.f, 330.f)); turn *= 1.3f; }
    else { want = norm(norm(spot + p->vel * 3.f - u.pos) + qright(u.q) * (0.25f * sinf(t * 0.8f + u.id))); V = std::max(slow ? 30.f : 120.f, std::min(V, p->speed * 0.85f)); }
    u.salvos = 0;
    int busy = 0; for (auto& o : G.units) if (o.alive && isDrone(o) && o.id != u.id && o.tag == 1) busy++;
    if (u.evadeTimer <= 0 && busy < (G.wave >= 3 ? 2 : 1)) { u.tag = 1; u.aiTimer = u.captureT = 0; }
  } else {                                                 // attack
    want = toAim;
    if (d < 1000.f) u.aiTimer += dt;
    if (tail && d < 1000.f) u.captureT += dt;              // seconds spent behind the player
    if (d < (slow ? 120.f : 200.f) || u.aiTimer > 8.f || u.captureT > 3.f + level) { u.tag = 0; u.evadeTimer = sR.range(5.f, 8.f) - 1.5f * level; }
  }
  // dodge: hard across the path of a missile, weaving now and then when in the player's sights
  bool chased = false;
  for (auto& m : G.projs) if (m.alive && !m.hostile && m.kind == PK_MISSILE && m.target == u.id && dist(m.pos, u.pos) < 900.f) {
    want = norm(cross(norm(m.vel), V3(0, 1, 0)) * (u.id & 1 ? 1.f : -1.f) + V3(0, 0.5f * sinf(t * 1.7f + u.id), 0)); turn *= 1.4f; chased = true;
  }
  if (hunt && !chased && d < 1400.f && sinf(t * 0.9f + u.id * 1.3f) > 0.f && dot(qfwd(p->q), norm(u.pos - at)) > 0.995f)
    want = norm(want + qright(u.q) * ((0.15f + 0.2f * level) * sinf(t * 1.5f + u.id * 2.f)) + V3(0, 0.15f * cosf(t * 1.1f + u.id), 0));
  for (auto& o : G.units) if (o.alive && o.id != u.id && isDrone(o) && dist(o.pos, u.pos) < 90.f) want = norm(want + norm(u.pos - o.pos + V3(0.1f, 0, 0)) * 0.7f);
  if (hunt) {                                              // about to collide: swerve
    V3 rel = at - u.pos, w = p->vel - u.vel; float tc = -dot(rel, w) / std::max(len2(w), 1.f);
    V3 miss = rel + w * tc;
    if (tc > 0 && tc < 2.5f && len(miss) < 55.f) { V3 away = len(miss) > 2.f ? norm(miss) * -1.f : V3(0, 1, 0); away = norm(away - fwd * dot(away, fwd)); want = norm(fwd + away * 1.2f); turn = std::max(turn, 0.9f); }
  }
  // stay clear of the ground
  float clear = slow ? 45.f : 80.f, rise = 0;
  for (float s = 0; s <= 3.f; s += 0.75f) {
    V3 q = u.pos + u.vel * s;
    rise = std::max(rise, gWorld.coverAt(q.x, q.z) + clear - q.y);   // drones go over caves, not through them
  }
  if (rise > 0) { want.y = std::max(want.y, 0.f) + sat(rise / 60.f) * 1.2f; want = norm(want); turn = std::max(turn, 0.9f); }
  // turn, banking into it
  float ang = acosf(clampf(dot(fwd, want), -1.f, 1.f));
  V3 nd = fwd;
  if (ang > 0.0005f) {
    V3 ax = cross(fwd, want);
    if (len(ax) < 0.001f) ax = qup(u.q);
    nd = norm(qrot(qaxis(norm(ax), std::min(ang, turn * dt)), fwd));
  }
  V3 pull = (nd - fwd) * (u.speed / std::max(dt, 0.001f) / 9.81f) + V3(0, 1, 0);
  u.q = qlook(nd, norm(qup(u.q) + (norm(pull) - qup(u.q)) * sat(dt * 4.f)));
  u.speed += clampf(V - u.speed, -50.f * dt, 45.f * dt);
  u.vel = nd * u.speed; u.pos += u.vel * dt;
  if (gWorld.inRoof(u.pos)) { addMsg("DRONE HIT THE ROCK", 0xFF60FF60u); killUnit(u.id, -1); G.kills++; return; }
  float gh = gWorld.floorAt(u.pos);
  u.pos.y = std::max(u.pos.y, gh + 8.f); u.agl = u.pos.y - gh;
  u.wantGear = false; u.gearPos = u.anim.gear = 0; u.anim.throttle = 1; u.anim.ab = u.ab = d > 2200.f ? 1.f : 0.55f; u.anim.rotor += dt * 30.f; u.anim.noFlame = false;
  if (!hunt) return;
  if (d < (p->radius + u.radius) * 0.5f) {                 // rammed
    int id = u.id; damageUnit(p->id, 35.f, id); addMsg("COLLISION WITH A DRONE", 0xFF5050FFu); killUnit(id, -1); G.kills++; return;
  }
  // shooting: short bursts, only a few drones at a time, never through hills
  float off = dot(nd, toAim);
  auto sees = [&] { for (float k = 0.1f; k < 1.f; k += 0.1f) { V3 q = u.pos + (at - u.pos) * k; if (gWorld.solidAt(q)) return false; } return true; };
  if (u.salvos == 0 && u.tag == 1 && u.fireTimer <= 0 && d < (slow ? 600.f : 900.f) && off > 0.97f) {
    int busy = 0; for (auto& o : G.units) if (o.alive && isDrone(o) && o.salvos > 0) busy++;
    if (busy < (G.wave >= 4 ? 2 : 1) && sees()) { u.salvos = heavy ? 7 : 5; u.reload = 0; }
    u.fireTimer = 0.4f;
  }
  if (u.salvos > 0 && u.reload <= 0) {
    u.reload = 0.12f;
    float e = 0.011f - 0.005f * level;
    if (off > 0.94f) shot(u, norm(toAim + qright(u.q) * sR.range(-e, e) + qup(u.q) * sR.range(-e, e)), false);
    if (--u.salvos == 0) u.fireTimer = sR.range(1.8f, 3.f) - level * 0.8f;
  }
  if (heavy && u.tag == 1 && u.loiterT <= 0 && sMissileWait <= 0 && d > (slow ? 500.f : 900.f) && d < (slow ? 1800.f : 3000.f) && off > 0.9f && sees()) {
    shot(u, nd, true); u.loiterT = sR.range(12, 18); sMissileWait = 9.f;
  }
}

bool dronesOut() { return G.mission.type == MT_DRONES || G.mission.type == MT_NEST; }

// ------------------------------------------------------------------ canyon chase: an unarmed courier drone runs for the far end
int spawnRunner(int canyon) {
  const Canyon& c = gWorld.canyons[canyon]; V3 p = gWorld.clearPoint(c, 2000.f); p.y = 90.f;
  int id = spawnUnit(M_DRONE2, T_ENEMY, p, 0, AI_RUNNER, true);
  Unit& u = G.units[id]; u.q = qlook(c.dir(2000.f)); u.vel = V3(); u.speed = 0; u.tag = canyon; u.captureT = 2000.f; u.hp = u.maxHp = 330.f; u.wp = 0; u.flares = 3;
  snprintf(u.name, sizeof u.name, "Courier drone");
  return id;
}
void stepRunner(Unit& u, float dt) {
  const Canyon& c = gWorld.canyons[u.tag]; Unit* p = playerUnit();
  float d = p ? dist(p->pos, u.pos) : 1e9f, base = p && p->type == M_A10 ? 135.f : 168.f, V = 0;
  if (!u.wp && d < 2600.f && !p->onGround) { u.wp = 1; addMsg("THE COURIER IS RUNNING - AFTER IT", 0xFF50D8FFu); }
  if (u.wp) V = d > 1500.f ? base * 0.72f : d < 300.f ? base * 1.12f : base;   // stays in reach, but never waits
  u.speed += clampf(V - u.speed, -40.f * dt, 60.f * dt); u.captureT += u.speed * dt;
  float s = u.captureT; auto P = [&](float a) { V3 q = gWorld.clearPoint(c, a); q.y = std::max(gWorld.groundAt(q.x, q.z), 9.f) + 62.f + 14.f * sinf(a * 0.006f); return q; };
  V3 at = P(s), was = u.pos, f = norm(P(s + 40.f) - P(s - 10.f)), g = norm(P(s + 110.f) - P(s + 60.f));
  u.pos = u.pos + (at - u.pos) * sat(dt * 6.f); u.vel = u.speed > 5.f ? (u.pos - was) / std::max(dt, 0.001f) : V3();
  float bank = clampf((f.x * g.z - f.z * g.x) * 6.f, -1.2f, 1.2f);
  Q want = qmul(qlook(f), qaxis(V3(0, 0, 1), -bank)); u.q = qslerp(u.q, want, sat(dt * 4.f));
  u.agl = u.pos.y - gWorld.groundAt(u.pos.x, u.pos.z); u.wantGear = false; u.gearPos = u.anim.gear = 0; u.anim.throttle = 1; u.anim.ab = u.ab = u.wp ? 0.9f : 0.2f; u.anim.noFlame = false;
  // three sets of flares, each fooling one missile
  u.flareCool -= dt;
  if (u.flareCool <= 0 && u.flares > 0) for (auto& m : G.projs) if (m.alive && !m.hostile && m.kind == PK_MISSILE && m.target == u.id && dist(m.pos, u.pos) < 420.f) {
    m.target = -1; u.flareCool = 1.5f; u.flares--; flareBurst(u); addMsg(u.flares ? "THE COURIER DROPPED FLARES" : "THE COURIER IS OUT OF FLARES", 0xFF40C0FFu); break;
  }
}

// ------------------------------------------------------------------ drone nest: generators on a canyon floor keep launching drones
static float sLaunch = 0;
void startNest(uint32_t seed) { sR = Rng(seed + 9); sMissileWait = 6; sLaunch = 4; G.wave = 2; G.waveT = -1; }
bool updateNest(Objective& o, float dt) {
  Unit* p = playerUnit(); if (!p) return false;
  sMissileWait -= dt; sLaunch -= dt;
  int left = 0, out = 0, from = -1; float best = 1e12f;
  for (int id : o.units) { Unit* t = U(id); if (!t || !t->alive) continue; left++; float d = dist(t->pos, p->pos); if (d < best) { best = d; from = id; o.pos = t->pos; } }
  for (auto& u : G.units) out += u.alive && isDrone(u);
  char b[96]; snprintf(b, sizeof b, "Destroy the generators in the canyon (%d left)", left); o.text = b;
  if (!left) {
    for (size_t i = 0; i < G.units.size(); i++) if (G.units[i].alive && isDrone(G.units[i])) { explode(G.units[i].pos, 10.f, 0, -1, T_ENEMY, 1.f); killUnit((int)i, -1); }
    addMsg("NEST DESTROYED - ALL DRONES DOWN", 0xFF60FF60u); return true;
  }
  if (sLaunch <= 0 && out < 3 && best < 4500.f && !p->onGround) {
    V3 at = U(from)->pos + V3(0, 70, 0); bool heavy = sR.chance(0.2f), slow = p->kind == K_HELI;
    int id = spawnUnit(heavy ? M_DRONE2 : M_DRONE, T_ENEMY, at, 0, AI_ENGAGE, true); Unit& u = G.units[id];
    u.q = qlook(norm(V3(p->pos.x - at.x, 300, p->pos.z - at.z) )); u.speed = slow ? 45.f : 120.f; u.vel = qfwd(u.q) * u.speed;
    u.home = at; u.fireTimer = 2; u.loiterT = sR.range(5, 9); u.aiTimer = 0; u.evadeTimer = 2; u.tag = 0;
    sLaunch = slow ? 26.f : 18.f; addMsg("DRONE LAUNCHED", 0xFF5050FFu);
  }
  return false;
}
