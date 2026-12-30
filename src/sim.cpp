#include "sim.h"
#include "progress.h"
#include "mp.h"
#include <SDL.h>
#include <cstdio>

Game G;
Settings gSet;

Unit* U(int id) { return (id >= 0 && id < (int)G.units.size()) ? &G.units[id] : nullptr; }
Unit* playerUnit() { Unit* u = U(G.player); return (u && u->alive) ? u : nullptr; }
V3 unitForward(const Unit& u) { return qfwd(u.q); }
bool isAircraft(const Unit& u) { return u.kind == K_JET || u.kind == K_HELI || u.kind == K_TRANSPORT; }
bool isGround(const Unit& u) { return !isAircraft(u); }
float groundHeightAt(float x, float z) { return gWorld.groundAt(x, z); }
bool atBase(const Base& b, V3 p) {
  return dist2d(b.pos, p) < 1200.f;
}
float terrainAGL(V3 p) { return p.y - gWorld.floorAt(p); }

void addMsg(const std::string& s, uint32_t col) {
  G.msgs.push_back({s, 6.f, col});
  if (G.msgs.size() > 6) G.msgs.erase(G.msgs.begin());
}
void playSound(int type, V3 pos, float vol) {
  if (G.sounds.size() < 64) G.sounds.push_back({type, pos, vol});
}

// ------------------------------------------------------------------ particles
void spawnParticle(V3 pos, V3 vel, float size, float grow, float life, const float* c0, const float* c1, uint8_t type, float drag, float grav) {
  if (G.parts.empty()) G.parts.resize(4500);
  Particle& p = G.parts[G.partCursor];
  G.partCursor = (G.partCursor + 1) % (int)G.parts.size();
  p.pos = pos; p.vel = vel; p.size = size; p.grow = grow; p.life = p.maxLife = life; p.drag = drag; p.grav = grav; p.type = type; p.alive = true;
  memcpy(p.c0, c0, 16); memcpy(p.c1, c1, 16);
}
void smokePuff(V3 pos, V3 vel, float size, float life, float dark, float alpha) {
  float c0[4] = {dark, dark, dark, alpha}, c1[4] = {dark * 1.3f, dark * 1.3f, dark * 1.3f, 0};
  spawnParticle(pos, vel, size, size * 2.2f, life, c0, c1, 0, 0.6f, -0.2f);
}
void fireGlow(V3 pos, V3 vel, float size, float life) {
  float c0[4] = {2.2f, 1.2f, 0.4f, 0.9f}, c1[4] = {0.6f, 0.1f, 0.02f, 0};
  spawnParticle(pos, vel, size, size * 0.6f, life, c0, c1, 1, 1.f, 0.f);
}

// ------------------------------------------------------------------ units
int spawnUnit(int type, Team team, V3 pos, float yaw, AIMode ai, bool airborne) {
  Unit u;
  u.id = (int)G.units.size();
  u.type = type; u.kind = gDefs[type].kind; u.team = team; u.alive = true;
  u.pos = pos; u.q = qeuler(yaw, 0, 0);
  u.hp = u.maxHp = gDefs[type].hp; u.radius = gDefs[type].radius;
  u.ai = ai;
  for (int i = 0; i < W_COUNT; i++) u.ammo[i] = fullAmmo(type, i);
  u.flares = gDefs[type].flares;
  if (u.kind == K_JET) { u.fuel = aeroFor(type).fuel; u.cThrottle = u.throttle = 0.6f; }
  if (u.kind == K_HELI) { u.fuel = heliFor(type).fuel; u.coll = u.cColl = heliFor(type).hoverColl; }
  if (airborne) {
    u.vel = qfwd(u.q) * (u.kind == K_HELI ? 0.f : gDefs[type].speed);
    u.wantGear = false; u.gearPos = 0; u.anim.gear = 0;
    u.cThrottle = u.throttle = 0.7f;
    u.rotorSpd = 1.f;
  } else {
    u.rotorSpd = u.kind == K_HELI ? 0.02f : 1.f;
    u.cThrottle = u.throttle = 0.f;
  }
  snprintf(u.name, sizeof u.name, "%s", gDefs[type].name);
  G.units.push_back(u);
  return u.id;
}

void explode(V3 pos, float radius, float dmg, int owner, Team team, float size) {
  (void)dmg; (void)owner; (void)team;
  float fc0[4] = {3.f, 1.6f, 0.5f, 1.f}, fc1[4] = {0.8f, 0.15f, 0.03f, 0};
  for (int i = 0; i < 14; i++) {
    V3 d(Rng(i * 7 + G.partCursor).range(-1, 1), Rng(i * 13 + 5 + G.partCursor).range(-0.2f, 1), Rng(i * 17 + 9 + G.partCursor).range(-1, 1));
    spawnParticle(pos + d * radius * 0.3f, d * radius * 1.2f, radius * 0.5f * size, radius * 1.4f * size, 0.9f, fc0, fc1, 1, 2.5f, 0);
  }
  for (int i = 0; i < 18; i++) {
    V3 d(Rng(i * 5 + 3 + G.partCursor).range(-1, 1), Rng(i * 11 + 1 + G.partCursor).range(0, 1.4f), Rng(i * 3 + 8 + G.partCursor).range(-1, 1));
    smokePuff(pos + d * radius * 0.4f, d * radius * 0.7f + V3(0, 4, 0), radius * 0.7f * size, 3.5f + (i % 5) * 0.5f, 0.07f, 0.7f);
  }
  Unit* p = playerUnit();
  if (p) { float d = dist(p->pos, pos); G.shake = std::max(G.shake, sat(1.f - d / 2500.f) * std::min(1.f, radius / 20.f)); }
  playSound(1, pos, std::min(1.f, radius / 15.f));
}

void killUnit(int id, int attacker) {
  (void)attacker;
  Unit* u = U(id);
  if (!u || !u->alive) return;
  u->alive = false;
  explode(u->pos, std::max(8.f, u->radius), 0, id, u->team, 1.f);
  if (u->isPlayer) {
    G.deaths++;
    G.respawn = true;
    if (mpActive()) mpPlayerDied(); else addMsg("AIRCRAFT LOST", 0xFF4040FFu);
  } else if (isAircraft(*u)) u->visible = false;
  else u->wreck = true;
}
void damageUnit(int id, float dmg, int attacker, bool crash) {
  Unit* u = U(id);
  if (!u || !u->alive) return;
  if (u->isPlayer && u->shieldOn && !crash) {        // the shield turns damage into lost energy
    float soak = std::min(dmg, G.energy / 0.7f);
    G.energy -= soak * 0.7f; dmg -= soak; u->shieldHit = 1.f; G.energyWait = 1.5f;
    if (G.energy <= 0.01f) { u->shieldOn = false; G.shieldWait = 5.f; addMsg("SHIELD BROKEN", 0xFF6060FFu); playSound(3, u->pos, 0.5f); }
    if (dmg <= 0) return;
  }
  u->hp -= dmg;
  u->hitFlash = 0.3f;
  if (u->isPlayer && dmg > 5.f) { G.hurt = std::min(1.f, G.hurt + dmg / 80.f); G.shake = std::max(G.shake, 0.4f); }
  if (u->hp <= 0) killUnit(id, attacker);
}

// ------------------------------------------------------------------ kinematic AI traffic
static void stepKinematic(Unit& u, float dt) {
  if (u.route.empty()) return;
  V3 tgt = u.route[u.wp % u.route.size()];
  V3 to = tgt - u.pos;
  float dh = sqrtf(to.x * to.x + to.z * to.z);
  if (dh < 600.f) { u.wp = (u.wp + 1) % (int)u.route.size(); }
  V3 fwd = qfwd(u.q);
  float cur = atan2f(fwd.x, -fwd.z), want = atan2f(to.x, -to.z);
  float dyaw = wrapPi(want - cur);
  float turn = clampf(dyaw, -0.15f * dt * 6.f, 0.15f * dt * 6.f);
  float bank = clampf(dyaw * 1.5f, -0.5f, 0.5f);
  float spd = u.tag == 1 ? 110.f : gDefs[u.type].speed;   // tag 1: slow target drone
  float groundY = gWorld.groundAt(u.pos.x, u.pos.z);
  float wantY = std::max(tgt.y, groundY + 250.f);
  float pitch = clampf((wantY - u.pos.y) * 0.01f, -0.15f, 0.15f);
  Q q = qeuler(cur + turn, pitch, bank);
  u.q = q;
  u.vel = qfwd(q) * spd;
  u.pos += u.vel * dt;
  u.speed = spd;
  u.wantGear = false; u.gearPos = 0; u.anim.gear = 0; u.anim.rotor += dt * 30.f; u.anim.throttle = 1;
  u.anim.noFlame = true;
}

// ------------------------------------------------------------------ player control
void updatePlayerControls(float dt, const bool* keys, float mdx, float mdy) {
  Unit* u = playerUnit();
  if (!u) return;
  auto K = [&](int sc) { return keys[sc]; };
  static float kp = 0, kr = 0, ky = 0;
  auto approach = [&](float& v, float t, float rate) { v += clampf(t - v, -rate * dt, rate * dt); };
  float tp = (K(SDL_SCANCODE_S) || K(SDL_SCANCODE_DOWN) ? 1.f : 0.f) - (K(SDL_SCANCODE_W) || K(SDL_SCANCODE_UP) ? 1.f : 0.f);
  float tr = (K(SDL_SCANCODE_D) || K(SDL_SCANCODE_RIGHT) ? 1.f : 0.f) - (K(SDL_SCANCODE_A) || K(SDL_SCANCODE_LEFT) ? 1.f : 0.f);
  float ty = (K(SDL_SCANCODE_E) ? 1.f : 0.f) - (K(SDL_SCANCODE_Q) ? 1.f : 0.f);
  if (gSet.invertY) tp = -tp;
  approach(kp, tp, 3.5f); approach(kr, tr, 3.5f); approach(ky, ty, 3.f);
  // mouse virtual stick
  if (gSet.mouseFlight) {
    G.stickX = clampf(G.stickX + mdx * 0.0018f * gSet.mouseSens, -1.f, 1.f);
    G.stickY = clampf(G.stickY + mdy * 0.0018f * gSet.mouseSens * (gSet.invertY ? -1.f : 1.f), -1.f, 1.f);
    if (fabsf(mdx) + fabsf(mdy) < 0.5f) { G.stickX *= (1.f - 0.6f * dt); G.stickY *= (1.f - 0.6f * dt); }
  } else { G.stickX = G.stickY = 0; }
  float dz = 0.04f;
  auto dead = [&](float v) { return fabsf(v) < dz ? 0.f : v; };
  u->cPitch = clampf(kp + dead(G.stickY), -1.f, 1.f);
  u->cRoll = clampf(kr + dead(G.stickX), -1.f, 1.f);
  u->cYaw = ky;
  float thr = (K(SDL_SCANCODE_LSHIFT) || K(SDL_SCANCODE_RSHIFT) || K(SDL_SCANCODE_PAGEUP) ? 1.f : 0.f) - (K(SDL_SCANCODE_LCTRL) || K(SDL_SCANCODE_RCTRL) || K(SDL_SCANCODE_PAGEDOWN) ? 1.f : 0.f);
  if (K(SDL_SCANCODE_Z) && u->kind != K_HELI) u->cThrottle = 1.f;      // Z = full throttle
  if (K(SDL_SCANCODE_C) && u->kind != K_HELI) u->cThrottle = 0.f;      // C = idle
  if (u->kind == K_HELI) u->cColl = clampf(u->cColl + thr * 0.35f * dt, 0.f, 1.f);
  else u->cThrottle = clampf(u->cThrottle + thr * 0.9f * dt, 0.f, 1.f);
  u->brake = K(SDL_SCANCODE_B);
  G.boostKey = K(SDL_SCANCODE_N);
  u->assist = gSet.assist;
  // hold Tab: turn toward the selected target (not in battles against people)
  G.chasing = false;
  auto roofed = [&](float s) { V3 q = u->pos + u->vel * s; float b, t; return gWorld.roofAt(q.x, q.z, b, t) && q.y < t; };
  G.chaseOff = !gWorld.caves.empty() && (roofed(0) || roofed(1.f) || roofed(2.f) || roofed(3.f));
  if (K(SDL_SCANCODE_TAB) && !G.chaseOff && !mpActive() && !u->onGround && !u->wantLift) if (Unit* t = U(G.target)) if (t->alive && t->team == T_ENEMY) {
    G.autopilot = false; G.chasing = true; u->assist = true; chaseSteer(*u, *t, 1.f, dt);
  }
  if (G.autopilot && !u->onGround) {
    autopilotStep(*u, G.apAlt, G.apHdg, G.apSpd, dt);
    if (fabsf(tp) + fabsf(tr) > 0.1f || fabsf(G.stickX) > 0.25f || fabsf(G.stickY) > 0.25f) { G.autopilot = false; addMsg("AUTOPILOT OFF", 0xFFFFC040u); }
  }
  // sharp turn: the key above Tab, or a side button of the mouse
  static float after = 0; bool was = u->sharpOn;
  bool key = K(SDL_SCANCODE_GRAVE) || (SDL_GetMouseState(nullptr, nullptr) & (SDL_BUTTON(SDL_BUTTON_X1) | SDL_BUTTON(SDL_BUTTON_X2)));
  static bool keyWas = false; bool fresh = key && !keyWas; keyWas = key;
  u->sharpOn = key && !mpActive() && !u->onGround && !u->wantLift && u->liftPos < 0.05f && u->fuel > 0;
  if (fresh && mpActive()) addMsg("NO SHARP TURNS IN BATTLES", 0xFF40C0FFu);
  float stick = fabsf(u->cRoll) > fabsf(u->cYaw) ? u->cRoll : u->cYaw;
  u->sharp = u->sharpOn && fabsf(stick) > 0.12f ? (stick > 0 ? 1.f : -1.f) : 0.f;
  if (u->sharpOn) { G.autopilot = false; after = 1.2f; if (u->kind == K_HELI) { u->cRoll = u->sharp * 0.5f; u->cYaw = 0; } }
  else {                                                   // let go: the wings come level by themselves unless the player steers
    if (was) { u->cRoll = 0; kr = 0; }
    after -= dt;
    if (after > 0 && fabsf(tr) < 0.1f && fabsf(G.stickX) < 0.12f && !G.chasing && !u->onGround && u->kind == K_JET) u->cRoll = clampf(asinf(clampf(qright(u->q).y, -1.f, 1.f)) * 1.8f, -1.f, 1.f);
  }
}
void playerToggleThrusters() {
  Unit* u = playerUnit();
  if (!u || u->kind != K_JET) return;
  if (!u->wantLift) {
    if (u->fuel <= 0) { addMsg("NO FUEL FOR THRUSTERS", 0xFF40C0FFu); return; }
    if (u->speed > 170.f) { addMsg("TOO FAST FOR THRUSTERS - SLOW BELOW 330 KT (170 m/s)", 0xFF40C0FFu); return; }
    u->wantLift = true; u->liftIdle = 0; u->wantGear = true; u->cThrottle = 0; G.autopilot = false;
    addMsg(u->onGround ? "THRUSTERS ON - HOLD S TO RISE" : "THRUSTERS ON - GEAR COMING DOWN", 0xFF80FF80u);
  } else if (u->onGround || dot(u->vel, qfwd(u->q)) > approachSpeed(u->type) * 0.97f) {
    if (!u->onGround && u->agl < 50.f) { addMsg("CLIMB FIRST - THE JET DIPS WHEN THRUSTERS STOP", 0xFF40C0FFu); return; }
    u->wantLift = false;
    u->cThrottle = u->onGround ? 0.f : 1.f;
    addMsg("THRUSTERS OFF", 0xFF80FF80u);
  } else addMsg("TOO SLOW TO FLY ON WINGS - FULL THROTTLE (Z) FIRST", 0xFF40C0FFu);
}
void playerToggleGear() {
  Unit* u = playerUnit();
  if (!u || u->kind == K_HELI) return;
  if (u->onGround && u->wantGear && u->gearPos > 0.5f) { addMsg("KEEP THE WHEELS DOWN ON THE GROUND", 0xFF40C0FFu); return; }
  u->wantGear = !u->wantGear;
  addMsg(u->wantGear ? "GEAR DOWN" : "GEAR UP", 0xFF80FF80u);
}

// ------------------------------------------------------------------ airport guidance
int navBase() {
  Unit* u = playerUnit();
  if (!u || G.bases.empty() || G.navMode < 0) return -1;
  if (G.navMode > 0 && G.navMode <= (int)G.bases.size()) return G.navMode - 1;
  // auto: the airfield the mission wants, otherwise the nearest
  for (auto& o : G.mission.obj) if (o.status == 0) {
    for (int i = 0; i < (int)G.bases.size(); i++) if (dist2d(o.pos, G.bases[i].pos) < 500.f) return i;
    break;
  }
  int best = 0;
  for (int i = 1; i < (int)G.bases.size(); i++) if (dist2d(G.bases[i].pos, u->pos) < dist2d(G.bases[best].pos, u->pos)) best = i;
  return best;
}
void playerCycleNav() {
  G.navMode = G.navMode < 0 ? 0 : (G.navMode < (int)G.bases.size() ? G.navMode + 1 : -1);
  addMsg(G.navMode < 0 ? "LANDING HELPER OFF" : (G.navMode == 0 ? "LANDING HELPER: AUTO" : "LANDING HELPER: " + G.bases[G.navMode - 1].name), 0xFFFFC878u);
}
Approach runwayApproach(const Unit& u, const Base& b) {
  Approach a;
  V3 ax(sinf(b.yaw), 0, cosf(b.yaw));
  V3 rel = u.pos - b.pos; rel.y = 0;
  float along = dot(rel, ax);
  // use the end we are nearest to; over the airfield itself, go by the direction of flight
  float s = fabsf(along) > b.length * 0.5f ? -along : dot(u.vel, ax);
  a.dir = ax * (s >= 0 ? 1.f : -1.f);
  a.aim = b.pos - a.dir * (b.length * 0.5f - std::min(250.f, b.length * 0.15f)); a.aim.y = b.groundY;
  V3 d = u.pos - a.aim;
  V3 right(-a.dir.z, 0, a.dir.x);
  float lat = dot(d, right);
  a.dist = -dot(d, a.dir);
  float base = std::max(a.dist, 300.f);
  a.loc = atan2f(lat, base);
  a.gs = atan2f(d.y - 2.f, base) - kGlide;   // wheels hang below the aircraft origin
  float vh = sqrtf(u.vel.x * u.vel.x + u.vel.z * u.vel.z);
  bool inbound = vh > 20.f && dot(u.vel, a.dir) > 0.5f * vh;
  a.active = b.hasRunway && u.kind == K_JET && !u.wantLift && !u.onGround && inbound && a.dist > -300.f && a.dist < 12000.f && fabsf(a.loc) < 35.f * DEG;
  if (a.active) for (float t = 600.f; t < a.dist; t += 150.f) {
    V3 p = a.aim - a.dir * t;
    if (gWorld.groundAt(p.x, p.z) > a.aim.y + t * tanf(kGlide) - 15.f) { a.terrain = true; break; }
  }
  return a;
}

// ------------------------------------------------------------------ simulation step
void simStep(float dt) {
  if (G.paused) return;
  G.time += dt;
  G.mission.elapsed += dt;
  G.shake = std::max(0.f, G.shake - dt * 1.2f);
  G.hurt = std::max(0.f, G.hurt - dt * 0.8f);
  for (auto& m : G.msgs) m.t -= dt;
  while (!G.msgs.empty() && G.msgs.front().t <= 0) G.msgs.erase(G.msgs.begin());

  for (auto& u : G.units) {
    if (!u.alive) continue;
    if (u.ai == AI_NET && u.ab > 0.3f && (int)(G.time * 40) % 2) for (auto& ex : gModels[u.type].exhaust) (hasPowers(u.type) ? energyGlow : fireGlow)(u.pos + qrot(u.q, ex), u.vel * 0.9f, 0.6f, 0.18f);
    u.boostVis += ((u.boosting ? 1.f : 0.f) - u.boostVis) * sat(dt * 4.f);
    u.shieldVis += ((u.shieldOn ? 1.f : 0.f) - u.shieldVis) * sat(dt * 6.f);
    u.shieldHit = std::max(0.f, u.shieldHit - dt * 3.f);
    if (u.boosting) for (auto& ex : gModels[u.type].exhaust) for (int k = 0; k < 6; k++) energyGlow(u.pos + qrot(u.q, ex) - u.vel * (dt * k / 6.f), u.vel * 0.15f, 0.6f, 0.32f);
    u.hitFlash = std::max(0.f, u.hitFlash - dt);
    if (u.kind == K_JET || u.kind == K_HELI) {
      if (u.ai == AI_PLAYER) stepFlight(u, dt);
      else if (u.ai == AI_ENGAGE) stepDrone(u, dt);
      else if (u.ai == AI_RUNNER) stepRunner(u, dt);
      else if (u.ai == AI_ROUTE) stepKinematic(u, dt);
      else if (u.ai == AI_STATIC) {
        // parked: keep still on ground
        u.anim.gear = 1; u.anim.noFlame = true; u.anim.rotor += dt * 2.f;
      }
    } else if (u.kind == K_TRANSPORT) {
      if (u.ai == AI_ROUTE) stepKinematic(u, dt);
    } else if (u.kind == K_TANK || u.kind == K_TRUCK || u.kind == K_APC) {
      if (u.ai == AI_GROUND_PATROL && !u.route.empty()) {
        V3 t = u.route[u.wp % u.route.size()];
        V3 to = t - u.pos; to.y = 0;
        float d = len(to);
        if (d < 15.f) u.wp++;
        else {
          V3 fwd = qfwd(u.q);
          float cur = atan2f(fwd.x, -fwd.z), want = atan2f(to.x, -to.z);
          float yaw = cur + clampf(wrapPi(want - cur), -0.5f * dt, 0.5f * dt);
          float sp = gDefs[u.type].speed;
          u.pos.x += sinf(yaw) * sp * dt; u.pos.z -= cosf(yaw) * sp * dt;
          float gy = gWorld.groundAt(u.pos.x, u.pos.z);
          V3 n = gWorld.normalAt(u.pos.x, u.pos.z);
          V3 f = V3(sinf(yaw), 0, -cosf(yaw));
          u.q = qlook(norm(f - n * dot(f, n)), n);
          u.pos.y = gy;
        }
      }
    }
    if (u.kind == K_HELI && u.ai == AI_STATIC) u.rotorSpd = 0.f;
    if (u.hp < u.maxHp * 0.5f && isAircraft(u)) {
      float k = 1.f - u.hp / u.maxHp;
      if (Rng((uint64_t)(G.time * 1000) + u.id).f() < k * dt * 30.f) smokePuff(u.pos - qfwd(u.q) * 2.f, u.vel * 0.9f, 1.5f, 2.5f, 0.05f, 0.6f);
      if (u.hp < u.maxHp * 0.25f && Rng((uint64_t)(G.time * 2000) + u.id).f() < dt * 20.f) fireGlow(u.pos - qfwd(u.q) * 2.f, u.vel * 0.95f, 1.8f, 0.5f);
    }
  }
  // player-specific
  Unit* p = playerUnit();
  if (p) {
    p->isPlayer = true;
    G.tipT = qup(p->q).y < 0.35f && p->agl < 6.f && p->speed < 4.f ? G.tipT + dt : 0.f;
    // engine/exhaust effects
    Model& M = gModels[p->type];
    if (p->kind == K_JET && p->ab > 0.3f) {
      for (auto& ex : M.exhaust) {
        V3 wp = p->pos + qrot(p->q, ex);
        if (Rng((uint64_t)(G.time * 3000) + p->id).f() < 0.4f) (hasPowers(p->type) ? energyGlow : fireGlow)(wp, p->vel * 0.9f - qfwd(p->q) * 15.f, 0.6f, 0.18f);
      }
    }
    if (fabsf(p->sharpVis) > 0.25f && p->kind == K_JET) {  // thruster plume on the outside of the turn
      V3 out = qright(p->q) * (p->sharpVis > 0 ? -1.f : 1.f);
      for (int k = 0; k < 3; k++) (hasPowers(p->type) ? energyGlow : fireGlow)(p->pos + qfwd(p->q) * (4.f - 4.f * k) + out * 1.8f, p->vel * 0.95f + out * 34.f, 0.45f, 0.14f);
    }
    if (p->kind == K_HELI && p->agl < 25.f && p->rotorSpd > 0.8f && p->coll > 0.4f) {
      float s = sat(1.f - p->agl / 25.f);
      if (Rng((uint64_t)(G.time * 5000)).f() < s * dt * 60.f) {
        V3 gp(p->pos.x + Rng((uint64_t)(G.time * 7000)).range(-8, 8), gWorld.groundAt(p->pos.x, p->pos.z) + 0.5f, p->pos.z + Rng((uint64_t)(G.time * 9000)).range(-8, 8));
        float dust = gWorld.theme == TH_DESERT ? 0.35f : (gWorld.theme == TH_ARCTIC ? 0.8f : 0.25f);
        smokePuff(gp, V3(Rng((uint64_t)(G.time * 1100)).range(-6, 6), 1.5f, Rng((uint64_t)(G.time * 1300)).range(-6, 6)), 2.5f, 1.8f, dust, 0.35f);
      }
    }
    // landing thrusters: four downward jets, dust when low
    if (p->liftPos > 0.1f) {
      float sc = std::max(1.f, M.length / 25.f);
      static int k = 0;
      for (int n = 0; n < 2; n++) {
        k = (k + 1) & 3;
        V3 lp((k & 1 ? 1.f : -1.f) * M.span * 0.12f, -0.8f * sc, (k & 2 ? 0.18f : -0.22f) * M.length);
        float c0[4] = {0.5f, 1.1f, 2.4f, 0.8f * p->liftPos}, c1[4] = {0.1f, 0.2f, 0.6f, 0};
        spawnParticle(p->pos + qrot(p->q, lp), p->vel - qup(p->q) * (22.f * sc), 0.5f * sc, 1.2f * sc, 0.22f, c0, c1, 1, 1.f, 0.f);
      }
      if (p->agl < 30.f * sc && Rng((uint64_t)(G.time * 6100)).f() < dt * 45.f) {
        float a = Rng((uint64_t)(G.time * 7300)).range(0, 2 * PI), dust = gWorld.theme == TH_DESERT ? 0.35f : (gWorld.theme == TH_ARCTIC ? 0.8f : 0.3f);
        V3 d(cosf(a), 0, sinf(a)), gp = p->pos + d * (5.f * sc); gp.y = gWorld.groundAt(gp.x, gp.z) + 0.6f;
        smokePuff(gp, d * 11.f + V3(0, 1.5f, 0), 2.2f * sc, 1.8f, dust, 0.3f);
      }
    }
    // wingtip vapour at high G
    if (p->kind == K_JET && p->gload > 6.f && Rng((uint64_t)(G.time * 4000)).f() < 0.7f) {
      for (int s = -1; s <= 1; s += 2) smokePuff(p->pos + qrot(p->q, V3(s * M.span * 0.5f, 0, 1.0f)), p->vel * 0.98f, 0.5f, 1.3f, 0.9f, 0.35f);
    }
    // G tunnel vision
    if (p->gload > 6.5f) p->gTunnel = std::min(1.f, p->gTunnel + (p->gload - 6.5f) * 0.12f * dt);
    else p->gTunnel = std::max(0.f, p->gTunnel - dt * 0.4f);
    if (p->gload < -2.f) p->gTunnel = std::min(1.f, p->gTunnel + 0.1f * dt);
    // full stop after a flight, away from any airbase
    if (!p->onGround && p->agl > 15.f) p->flown = true;
    if (p->kind == K_JET && p->flown && p->onGround && p->speed < 2.f) {
      p->flown = false;
      bool at = false;
      for (auto& b : G.bases) if (atBase(b, p->pos)) at = true;
      if (!at) addMsg("FIELD LANDING - FULL THROTTLE TO TAKE OFF AGAIN", 0xFF60FF60u);
    }
    // resupply
    bool nearBase = false;
    for (auto& b : G.bases) if (b.team == T_FRIEND && atBase(b, p->pos)) nearBase = true;
    if (nearBase && p->onGround && p->speed < 4.f) {
      G.resupplyT += dt;
      if (G.resupplyT > 3.f && !G.resupplied) {
        G.resupplied = true;
        float full = p->kind == K_HELI ? heliFor(p->type).fuel : aeroFor(p->type).fuel;
        bool needed = p->fuel < full * 0.97f || p->hp < p->maxHp || G.flares < fullFlares();
        for (int w = 0; w < W_COUNT; w++) needed |= p->ammo[w] < fullAmmo(p->type, w);
        p->fuel = p->kind == K_HELI ? heliFor(p->type).fuel : aeroFor(p->type).fuel;
        p->hp = p->maxHp; G.flares = fullFlares();
        for (int w = 0; w < W_COUNT; w++) p->ammo[w] = fullAmmo(p->type, w);
        if (needed) addMsg("REFUELED, REARMED AND REPAIRED", 0xFF80FF80u);
      }
    } else { G.resupplyT = 0; if (!nearBase || !p->onGround || p->speed > 10.f) G.resupplied = false; }
  }
  // particles
  for (auto& pt : G.parts) {
    if (!pt.alive) continue;
    pt.life -= dt;
    if (pt.life <= 0) { pt.alive = false; continue; }
    pt.vel = pt.vel * (1.f - pt.drag * dt) + V3(0, pt.grav * dt, 0);
    pt.pos += pt.vel * dt;
    pt.size += pt.grow * dt;
  }
  updateMission(dt);
}
