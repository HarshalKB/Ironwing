// Flight dynamics: fixed-wing (FBW-assisted) and helicopter, with landing gear ground contact
#include "sim.h"
#include "progress.h"
#include <cstdio>
#include <cstdlib>

UnitDef gDefs[M_COUNT];

static AeroDef sAero[4];   // F16, F22, A10, Nova
static HeliDef sHeli[2];   // AH64, UH60

void initDefs() {
  for (auto& d : gDefs) { d.name = "?"; d.kind = K_DECOR; d.hp = 100; d.radius = 5; d.speed = 0; d.playable = false; d.role = ""; for (int& a : d.ammo) a = 0; d.flares = 0; d.gunDmg = 0; d.gunRate = 0; }
  auto set = [](int m, const char* n, UKind k, float hp, float r, float spd, bool play, const char* role) {
    gDefs[m].name = n; gDefs[m].kind = k; gDefs[m].hp = hp; gDefs[m].radius = r; gDefs[m].speed = spd; gDefs[m].playable = play; gDefs[m].role = role;
  };
  set(M_F16, "F-16C Viper", K_JET, 100, 8, 250, true, "Multirole fighter - fast, agile, forgiving");
  set(M_F22, "F-22 Raptor", K_JET, 120, 10, 270, true, "Air superiority - supercruise, huge thrust");
  set(M_NOVA, "X-77 Nova", K_JET, 100, 9, 280, true, "Experimental energy jet - laser, shield, hyper boost");
  set(M_A10, "A-10C Warthog", K_JET, 220, 10, 140, true, "Attack jet - slow, tough, stable low-level flyer");
  set(M_AH64, "AH-64 Apache", K_HELI, 140, 7, 60, true, "Attack helicopter - agile, hover capable");
  set(M_UH60, "UH-60 Black Hawk", K_HELI, 120, 9, 55, true, "Utility helicopter - transport and rescue");
  set(M_C130, "C-130 Hercules", K_TRANSPORT, 300, 22, 120, false, "Transport");
  set(M_FLANKER, "Su-27", K_JET, 100, 11, 250, false, "Fighter");
  set(M_DRONE, "Attack drone", K_JET, 60, 6, 210, false, "Drone");
  set(M_DRONE2, "Hunter drone", K_JET, 150, 8, 200, false, "Heavy drone");
  set(M_MI28, "Mi-28", K_HELI, 140, 7, 60, false, "Helicopter");

  AeroDef& f = sAero[0];  // F-16
  f = {9500, 3200, 27.9f, 9.96f, 0.05f, 3.6f, 0.44f, 0.021f, 0.12f, 0.9f, 79000, 129000, 0.85f, 0.05f, 12000, 75000, 80000, 7.f, 10.f, 3.f, 3.6f, 0.9f, 9.f, -3.f, 0.40f, 1.0f, 7.3f, 0.02f, 0.3f, 0.03f, 0.03f, 4500};
  AeroDef& r = sAero[1];  // F-22
  r = {19500, 8200, 78.0f, 13.56f, 0.04f, 3.4f, 0.50f, 0.017f, 0.15f, 1.0f, 210000, 312000, 0.9f, 0.04f, 35000, 190000, 210000, 6.f, 9.f, 2.8f, 3.2f, 0.9f, 9.f, -3.f, 0.45f, 2.0f, 10.f, 0.02f, 0.3f, 0.03f, 0.03f, 4500};
  AeroDef& a = sAero[2];  // A-10
  a = {13000, 4800, 47.0f, 17.5f, 0.15f, 4.6f, 0.30f, 0.040f, 0.062f, 1.2f, 70000, 0, 0.55f, 0.10f, 120000, 160000, 260000, 3.f, 4.f, 1.5f, 1.6f, 0.5f, 5.5f, -2.f, 0.26f, 1.2f, 0, 0.03f, 0.4f, 0.05f, 0.04f, 2500};
  AeroDef& n = sAero[3]; n = r;   // Nova: an F-22 airframe on a diet
  n.mass = 16500; n.fuel = 7000; n.thrustMil = 200000; n.thrustAB = 300000; n.S = 74; n.b = 14; n.rollRate = 3.9f; n.rollAcc = 11; n.pitchAcc = 7; n.gMax = 10; n.waveCD = 0.03f;
  sHeli[0] = {7000, 1100, 7.3f, 1.7f, 0.58f, 0.40f, 0.30f, 1.3f, 4.5f, 7.f, 12.f, 0.35f};
  sHeli[1] = {8500, 1300, 8.2f, 1.65f, 0.60f, 0.38f, 0.28f, 1.1f, 5.5f, 8.f, 14.f, 0.38f};
}
const AeroDef& aeroFor(int type) { return type == M_NOVA ? sAero[3] : type == M_F22 || type == M_FLANKER ? sAero[1] : (type == M_A10 ? sAero[2] : sAero[0]); }
const HeliDef& heliFor(int type) { return type == M_UH60 ? sHeli[1] : sHeli[0]; }

float approachSpeed(int type) { return type == M_A10 ? 72.f : 85.f; }

float airDensity(float h) { return 1.225f * expf(-std::max(h, 0.f) / 8500.f); }
float speedOfSound(float h) { return 340.3f - 0.0041f * std::min(std::max(h, 0.f), 11000.f); }

// ------------------------------------------------------------------ ground contact
struct Contact { V3 F; V3 Tq; bool any = false; bool belly = false; bool wheels = false; float impact = 0, wheelImpact = 0; };

static Contact groundContact(Unit& u, float mass, const V3& I, bool gearOn, bool heli, float dt) {
  Contact c;
  Model& M = gModels[u.type];
  Q qc = qconj(u.q);
  auto probe = [&](V3 pb, bool wheel, bool steer) {
    V3 pw = u.pos + qrot(u.q, pb);
    float gh = gWorld.floorAt(pw);
    float pen = gh - pw.y;
    if (pen <= 0) return;
    V3 n = gWorld.floorNormal(pw);
    if (gh <= 0.01f && gWorld.heightAt(pw.x, pw.z) < 0) n = V3(0, 1, 0);
    V3 vp = u.vel + qrot(u.q, cross(u.w, pb));
    float vn = dot(vp, n);
    if (!wheel) {  // belly / body strike
      c.belly = true;
      c.impact = std::max(c.impact, -vn);
      float k = mass * 40.f;
      float Fn = std::max(0.f, k * pen - mass * 6.f * vn);
      V3 F = n * Fn;
      V3 vt = vp - n * vn;
      F -= vt * (mass * 1.5f);
      c.F += F; c.Tq += qrot(qc, cross(qrot(u.q, pb), F));
      c.any = true;
      return;
    }
    float k = mass * 9.81f * 2.4f, cd = 2.f * sqrtf(k * mass / 3.f) * 0.55f;
    float Fn = std::max(0.f, k * pen - cd * vn);
    if (Fn > mass * 9.81f * 3.5f) Fn = mass * 9.81f * 3.5f;
    c.wheels = true;
    // Jets: judge the hit by the aircraft's own sink into the ground. The nosewheel slapping down after
    // the mains touch moves far faster than the airframe and would wreck a gentle landing.
    float sink = heli ? -vn : std::min(-vn, -dot(u.vel, n) + 1.f);
    c.wheelImpact = std::max(c.wheelImpact, sink * (pen > 0.25f ? 1.f : 0.5f));
    c.impact = std::max(c.impact, c.wheelImpact);
    V3 F = n * Fn;
    V3 fwd = qfwd(u.q), rgt = qright(u.q);
    if (steer && !heli) { float st = u.cYaw * 0.55f * (1.f - sat(len(u.vel) / 60.f)); fwd = qrot(qaxis(V3(0, 1, 0), -st), fwd); rgt = qrot(qaxis(V3(0, 1, 0), -st), rgt); }
    fwd = norm(fwd - n * dot(fwd, n)); rgt = norm(cross(fwd, n)) * -1.f;
    float vl = dot(vp, rgt), vf = dot(vp, fwd);
    float mu = 0.9f * Fn;
    F += rgt * (-std::min(std::max(vl * mass * 3.f, -mu), mu));
    float roll = (u.brake ? 0.45f : (heli || gWorld.pavedAt(pw.x, pw.z) ? 0.025f : 0.07f)) * Fn + (heli ? 0.4f * Fn : 0.f);
    F += fwd * (-std::min(std::max(vf * mass * 2.f, -roll), roll));
    c.F += F; c.Tq += qrot(qc, cross(qrot(u.q, pb), F));
    c.any = true;
  };
  if (gearOn) for (size_t i = 0; i < M.gearPts.size(); i++) probe(M.gearPts[i], true, i == 0);
  // body points: nose, tail, wingtips, belly
  float L = M.length * 0.5f, S = M.span * 0.5f;
  if (u.kind == K_HELI) { probe(V3(0, 2.6f, 0.2f), false, false); probe(V3(0, 0.8f, 8.5f), false, false); probe(V3(0, -0.9f, -3), false, false); probe(V3(S, 0, 0), false, false); probe(V3(-S, 0, 0), false, false); }
  else {
    probe(V3(0, -0.4f, -L), false, false); probe(V3(0, 0, L), false, false);
    probe(V3(S, -0.2f, 1), false, false); probe(V3(-S, -0.2f, 1), false, false);
    if (!gearOn) probe(V3(0, -0.9f, 0), false, false);
    probe(V3(0, 1.2f, 0), false, false);
  }
  return c;
}

static V3 inertiaOf(const Unit& u) {
  if (u.kind == K_HELI) { const HeliDef& h = heliFor(u.type); return V3(h.mass * 4.5f, h.mass * 6.f, h.mass * 3.f); }
  const AeroDef& a = aeroFor(u.type);
  return V3(a.Ix, a.Iy, a.Iz);
}

// ------------------------------------------------------------------ fixed wing
static void stepPlane(Unit& u, float dt) {
  const AeroDef& A = aeroFor(u.type);
  const float g = 9.81f;
  float mass = A.mass + u.fuel;
  Q qc = qconj(u.q);
  V3 vb = qrot(qc, u.vel);
  float V = std::max(len(vb), 0.5f);
  float h = u.pos.y;
  float rho = airDensity(h);
  float qd = 0.5f * rho * V * V;
  float a_s = speedOfSound(h);
  float mach = V / a_s;
  float alpha = atan2f(-vb.y, -vb.z);
  float beta = asinf(clampf(vb.x / V, -1.f, 1.f));
  if (vb.z > 0) { alpha = atan2f(-vb.y, std::max(-vb.z, 0.001f)); }
  u.alpha = alpha; u.beta = beta; u.speed = V; u.mach = mach; u.rho = rho;
  // lift/drag coefficients
  float as = A.alphaStall, aa = fabsf(alpha);
  float cl = A.CL0 + A.CLa * clampf(alpha, -as, as) + (u.flaps ? A.flapCL : 0.f) * 0.5f * (u.gearPos > 0.5f ? 1.f : 0.f);
  float sPost = smooth(as, as + 0.14f, aa);
  float clMax = A.CL0 + A.CLa * as;
  float clPost = sgn(alpha) * (clMax * 0.72f * (1.f - 0.4f * smooth(as, 0.9f, aa)));
  float CL = mixf(cl, clPost, sPost);
  float CD = A.CD0 + A.k * CL * CL + 1.1f * sinf(aa) * sinf(aa) * sPost + (A.gearCD * u.gearPos) + (u.flaps ? A.flapCD : 0.f) + A.brakeCD * u.brakePos;
  CD += A.waveCD * smooth(A.machCrit, A.machCrit + 0.3f, mach) * (1.f - 0.45f * smooth(1.3f, 2.2f, mach));
  CD *= 1.f - 0.45f * u.boostVis;
  u.stalled = aa > as * 0.98f && V < 140.f;
  // thrust
  float thrCmd = clampf(u.cThrottle, 0.f, 1.f);
  float rate = thrCmd > u.throttle ? 0.55f : 1.0f;
  u.throttle += clampf(thrCmd - u.throttle, -rate * dt, rate * dt);
  float thr = u.throttle;
  float dmgF = u.hp < u.maxHp * 0.4f ? 0.6f + u.hp / (u.maxHp * 0.4f) * 0.4f : 1.f;
  float ab = A.thrustAB > 0 ? smooth(0.9f, 0.98f, thr) : 0.f;
  float base = A.thrustMil * (0.04f + 0.96f * powf(sat(thr / 0.92f), 1.3f));
  float T = mixf(base, A.thrustAB > 0 ? A.thrustAB : base, ab);
  T *= powf(rho / 1.225f, 0.72f) * (1.f + 0.2f * sat(mach)) * dmgF;
  if (u.isPlayer) T *= 1.f + 0.07f * upg(UP_ENGINE);
  if (u.fuel <= 0) { T = 0; ab = 0; }
  u.ab = mixf(u.ab, ab, sat(dt * 4.f));
  float burn = (A.burnMil * (0.25f + 0.75f * sat(thr / 0.92f)) + (A.burnAB - A.burnMil) * ab) * (u.fuel > 0 ? 1.f : 0.f);
  u.fuel = std::max(0.f, u.fuel - burn * dt);
  if (u.isPlayer) CL *= 1.f + 0.05f * upg(UP_WINGS) * (1.f - u.gearPos);   // landings feel the same with every upgrade
  // forces
  V3 vhat = u.vel / std::max(len(u.vel), 0.1f);
  V3 rgt = qright(u.q), fwd = qfwd(u.q), upb = qup(u.q);
  V3 Ld = cross(rgt, vhat);
  Ld = len2(Ld) > 1e-6f ? norm(Ld) : upb;
  float qS = qd * A.S;
  V3 Fa = Ld * (CL * qS) - vhat * (CD * qS) + rgt * (-A.CYb * beta * qS);
  V3 Ft = fwd * (T + u.boostVis * 48.f * mass * sat(1.6f - V / 700.f));   // hyper boost
  V3 F = Fa + Ft + V3(0, -mass * g, 0);
  u.gload = dot(Fa + Ft, upb) / (mass * g);
  // controls -> angular acceleration
  float auth = sat((qd - 600.f) / (A.qAuth - 600.f)) * (1.f - 0.55f * sPost) * (0.5f + 0.5f * u.hp / u.maxHp);
  float cp = u.cPitch, cr = u.cRoll, cy = u.cYaw;
  if (u.assist && u.onGround) { if (cp < 0) cp *= 0.1f; cr *= 0.2f; }   // rolling on the wheels: a careless push must not tip the jet over
  V3 I = inertiaOf(u);
  V3 wdot(0, 0, 0);
  if (u.assist) {
    // alpha limiter + G command
    float nzMax = (A.gMax + (u.isPlayer ? 0.7f * upg(UP_WINGS) : 0.f)) * (0.55f + 0.45f * u.hp / u.maxHp), nzMin = A.gMin;
    float alphaLim = A.alphaLim;
    float lim = 1.f - smooth(alphaLim - 0.08f, alphaLim + 0.05f, alpha);
    float nzCmd;
    if (cp >= 0) nzCmd = 1.f + cp * (nzMax - 1.f) * lim; else nzCmd = 1.f + cp * (1.f - nzMin);
    float upW = dot(upb, V3(0, 1, 0));
    float wCmd = g * (nzCmd - upW) / V;
    wCmd = clampf(wCmd, -1.2f, 1.2f);
    // auto-trim alpha hold to damp pitch drift
    float Lreq = mass * g * std::max(upW, 0.f);
    float aTrim = clampf((Lreq / (std::max(qS, 1.f)) - A.CL0) / A.CLa, -0.05f, as * 0.7f);
    float stab = -2.0f * (alpha - aTrim) * sat(qd / 4000.f) * (fabsf(cp) < 0.05f ? 1.f : 0.f);
    wdot.x = clampf(7.f * (wCmd - u.w.x), -A.pitchAcc, A.pitchAcc) * auth + stab;
    float rr = A.rollRate * (1.f - 0.4f * smooth(0.25f, 0.5f, alpha));
    wdot.z = clampf(9.f * (-cr * rr - u.w.z), -A.rollAcc, A.rollAcc) * auth;
    wdot.y = clampf(6.f * (-cy * A.yawRate - u.w.y), -A.yawAcc, A.yawAcc) * auth;
    wdot.y += -3.0f * beta * sat(qd / 3000.f);
    // keep roll-induced yaw coordinated
  } else {
    wdot.x = cp * A.pitchAcc * 0.6f * auth - 1.4f * u.w.x * sat(qd / 5000.f) - 3.f * (alpha - 0.05f) * sat(qd / 5000.f);
    wdot.z = -cr * A.rollAcc * 0.5f * auth - 1.8f * u.w.z * sat(qd / 5000.f);
    wdot.y = -cy * A.yawAcc * 0.5f * auth - 1.2f * u.w.y * sat(qd / 5000.f) - 3.0f * beta * sat(qd / 3000.f);
  }
  // stall: nose drop and wing drop
  float sAir = sat(qd / 1200.f);   // aerodynamic, so it fades out with airspeed
  wdot.x -= 1.4f * sPost * sgn(alpha) * sAir;
  wdot.z += 0.8f * sPost * sAir * sinf(u.pos.x * 0.07f + (float)(u.id));
  // air brake: strong at speed, fading out before landing speed so approaches do not change
  float grab = std::max(u.brakePos, u.sharpOn ? 0.9f * fabsf(u.sharpVis) * smooth(115.f, 135.f, V) : 0.f);
  if (u.isPlayer && !u.onGround && grab > 0) F += u.vel * (-mass * 24.f * grab * (A.thrustAB > 0 ? smooth(85.f, 125.f, V) : smooth(75.f, 110.f, V)) / V);
  // landing thrusters: take over lift, braking and levelling. Stick = up/down and sideways, throttle = forward speed
  if (u.parked) { if (u.cThrottle > 0.1f || !u.onGround) u.parked = false; else u.brake = true; }
  float lt = u.wantLift && u.fuel > 0 ? 1.f : 0.f;
  u.liftPos += clampf(lt - u.liftPos, -dt * 0.7f, dt * 0.9f);
  if (u.liftPos > 0) {
    float l = u.liftPos;
    float wheelY = gModels[u.type].gearPts.empty() ? 0.f : gModels[u.type].gearPts[0].y;
    float ht = std::max(0.f, h + wheelY - gWorld.floorAt(u.pos));
    V3 fh = norm(V3(fwd.x, 0, fwd.z)), rh(-fh.z, 0, fh.x);
    float down = clampf(ht * 0.2f, 1.f, 12.f);                       // hands off: quick when high, 1 m/s at touchdown
    float vs = cp > 0.05f ? mixf(-down, 8.f, cp) : -down * (1.f + 0.5f * std::max(-cp, 0.f));
    V3 vT = fh * (u.cThrottle * 1.3f * approachSpeed(u.type)) + rh * (cr * 8.f);
    V3 aH = (V3(vT.x, 0, vT.z) - V3(u.vel.x, 0, u.vel.z)) * 0.8f;
    float aMax = 8.f, aL = len(aH);
    if (aL > aMax) aH = aH * (aMax / aL);
    float aV = clampf(1.6f * (vs - u.vel.y), -6.f, 14.f);
    F = F * (1.f - l) + V3(aH.x, aV, aH.z) * (mass * l);
    // level off, then match the slope of the ground just before touchdown
    V3 tUp = norm(vmix(gWorld.normalAt(u.pos.x, u.pos.z), V3(0, 1, 0) + aH * 0.012f, smooth(3.f, 15.f, ht)));
    V3 e = qrot(qc, cross(upb, tUp));
    float gn = 1.8f;
    V3 wT(clampf(e.x * gn, -0.6f, 0.6f), -cy * 0.6f, clampf(e.z * gn, -0.6f, 0.6f));
    wdot = wdot * (1.f - l) + (wT - u.w) * (4.f * l);
    if (l > 0.5f) u.stalled = false;
    u.fuel = std::max(0.f, u.fuel - A.burnMil * 1.5f * l * dt);
    // shut down by themselves once parked
    if (u.onGround && len(u.vel) < 1.5f && cp < 0.05f && u.cThrottle < 0.1f) { u.liftIdle += dt; if (u.liftIdle > 0.5f) u.parked = u.brake = true; if (u.liftIdle > 2.5f) u.wantLift = false; } else u.liftIdle = 0;
  }
  // ground
  Contact c = groundContact(u, mass, I, u.gearPos > 0.9f, false, dt);
  u.onGround = c.any;
  if (getenv("DBGF") && c.any && u.cPitch > 0.5f) { static int n=0; if (++n % 120 == 0) printf("wdot.x=%.2f Tq.x/I=%.2f Fy=%.0f belly=%d impact=%.1f gearPts=%zu g0=(%.2f,%.2f,%.2f) auth=%.2f wCmd.. \n", wdot.x, c.Tq.x/I.x, c.F.y, c.belly, c.impact, gModels[u.type].gearPts.size(), gModels[u.type].gearPts[0].x, gModels[u.type].gearPts[0].y, gModels[u.type].gearPts[0].z, auth); }
  if (c.any) {
    F += c.F;
    if (cp > 0) wdot.x += (1.f - u.liftPos) * 10.f * cp * sat((qd - 1200.f) / 2500.f);   // rotation authority (nose-wheel unloading)
    wdot.x += c.Tq.x / I.x; wdot.y += c.Tq.y / I.y; wdot.z += c.Tq.z / I.z;
    // A wheel impact lasts many substeps: charge each bump once, by its peak, not once per substep.
    auto gearCost = [](float v) { return v > 6.f ? (v - 5.f) * 15.f : 0.f; };
    if (c.belly && c.impact > 12.f) damageUnit(u.id, (c.impact - 10.f) * 12.f, -1, true);
    else {
      if (c.wheelImpact > u.gearHit) { float d = gearCost(c.wheelImpact) - gearCost(u.gearHit); if (d > 0) damageUnit(u.id, d, -1, true); u.gearHit = c.wheelImpact; }
      if (c.belly && len(u.vel) > 3.f) damageUnit(u.id, len(u.vel) * dt * (c.wheels ? 0.5f : 2.f), -1, true);   // brief scrape while rolling on the gear vs sliding on the belly
    }
    u.w *= (1.f - 2.f * dt);
  }
  u.gearHit = std::max(0.f, u.gearHit - 6.f * dt);
  u.vel += F / mass * dt;
  u.pos += u.vel * dt;
  u.w += wdot * dt;
  u.q = qintegrate(u.q, u.w, dt);
  // water impact
  if (u.pos.y - gWorld.floorAt(u.pos) < 0.5f && u.alive && gWorld.waterAt(u.pos.x, u.pos.z)) damageUnit(u.id, 9999.f, -1, true);
  // gear actuator
  float gt = u.wantGear ? 1.f : 0.f;
  u.gearPos += clampf(gt - u.gearPos, -dt * 0.25f, dt * 0.25f);
  u.brakePos += clampf((u.brake ? 1.f : 0.f) - u.brakePos, -dt * 2.f, dt * 2.f);
  // anim
  u.anim.elev = clampf(u.cPitch, -1, 1); u.anim.ail = clampf(u.cRoll, -1, 1); u.anim.rud = clampf(u.cYaw, -1, 1);
  u.anim.gear = u.gearPos; u.anim.brake = u.brakePos; u.anim.ab = u.ab; u.anim.throttle = u.throttle;
}

// ------------------------------------------------------------------ helicopter
static void stepHeli(Unit& u, float dt) {
  const HeliDef& H = heliFor(u.type);
  const float g = 9.81f;
  float mass = H.mass + u.fuel;
  Q qc = qconj(u.q);
  V3 vb = qrot(qc, u.vel);
  float V = len(u.vel);
  float h = u.pos.y;
  float gh = gWorld.floorAt(u.pos);
  float agl = h - gh;
  float rho = airDensity(h);
  u.speed = V; u.rho = rho; u.vspeed = u.vel.y;
  u.rotorSpd = std::min(1.f, u.rotorSpd + dt * 0.1f);
  float thrCmd = clampf(u.cColl, 0.f, 1.f);
  u.coll += clampf(thrCmd - u.coll, -dt * 0.9f, dt * 0.9f);
  float rs = u.rotorSpd;
  float ge = 1.f + 0.22f * expf(-std::max(agl, 0.f) / H.rotorR);
  float tl = 1.f + 0.10f * smooth(0.f, 22.f, std::sqrt(vb.x * vb.x + vb.z * vb.z));
  float dmgF = 0.65f + 0.35f * u.hp / u.maxHp;
  float T = H.thrustMax * mass * g * (u.coll / 1.0f) * rs * rs * powf(rho / 1.225f, 0.85f) * ge * tl * dmgF;
  float more = u.isPlayer ? 1.f + 0.07f * upg(UP_WINGS) : 1.f;
  if (u.isPlayer) T *= 1.f + 0.04f * upg(UP_ENGINE);
  if (u.fuel <= 0) T = 0;
  u.fuel = std::max(0.f, u.fuel - H.burn * (0.4f + 0.6f * u.coll) * dt);
  V3 upb = qup(u.q), fwd = qfwd(u.q), rgt = qright(u.q);
  // drag in body axes
  V3 Fd(-sgn(vb.x) * 0.5f * rho * vb.x * vb.x * H.cdaS, -sgn(vb.y) * 0.5f * rho * vb.y * vb.y * H.cdaV - vb.y * mass * 0.35f, -sgn(vb.z) * 0.5f * rho * vb.z * vb.z * H.cdaF);
  V3 F = upb * T + qrot(u.q, Fd) + V3(0, -mass * g, 0);
  u.gload = dot(upb * T, V3(0, 1, 0)) / (mass * g);
  u.gload = T / (mass * g);
  // attitude control
  float pitch = asinf(clampf(fwd.y, -1.f, 1.f));
  float bank = asinf(clampf(-rgt.y, -1.f, 1.f));
  V3 I = inertiaOf(u);
  V3 wdot(0, 0, 0);
  float auth = (0.45f + 0.55f * rs) * (0.5f + 0.5f * u.hp / u.maxHp);
  if (u.assist) {
    float pCmd = u.cPitch >= 0 ? u.cPitch * H.tiltMin : u.cPitch * H.tiltMax * more;   // pull = nose up
    float rCmd = u.cRoll * H.tiltMax * 0.9f * more;
    float wx = clampf(2.2f * (pCmd - pitch), -0.9f, 0.9f);
    float wz = clampf(-2.2f * (rCmd - bank), -0.9f, 0.9f);
    wdot.x = clampf(5.f * (wx - u.w.x), -3.5f, 3.5f) * auth;
    wdot.z = clampf(5.f * (wz - u.w.z), -3.5f, 3.5f) * auth;
    wdot.y = clampf(4.f * (-u.cYaw * H.yawRate * more - u.w.y), -2.5f, 2.5f) * auth;
    float vh = std::sqrt(vb.x * vb.x + vb.z * vb.z);
    wdot.y += -1.2f * atan2f(vb.x, std::max(-vb.z, 1.f)) * smooth(8.f, 25.f, vh);
  } else {
    wdot.x = u.cPitch * 1.8f * auth - 0.9f * u.w.x;
    wdot.z = -u.cRoll * 2.2f * auth - 0.9f * u.w.z;
    wdot.y = -u.cYaw * 1.8f * auth - 0.9f * u.w.y;
  }
  Contact c = groundContact(u, mass, I, true, true, dt);
  u.onGround = c.any && agl < 3.f;
  if (c.any) {
    F += c.F;
    wdot.x += c.Tq.x / I.x; wdot.y += c.Tq.y / I.y; wdot.z += c.Tq.z / I.z;
    if (c.belly && c.impact > 5.f) damageUnit(u.id, (c.impact - 4.f) * 20.f, -1, true);
    else if (!c.belly && c.impact > 5.5f) damageUnit(u.id, (c.impact - 5.f) * 18.f, -1, true);
    if (u.onGround) u.w *= (1.f - 2.f * dt);
  }
  u.vel += F / mass * dt;
  u.pos += u.vel * dt;
  u.brakePos += clampf((u.brake && !u.onGround ? 1.f : 0.f) - u.brakePos, -dt * 2.f, dt * 2.f);   // B in the air: slow down
  if (u.isPlayer) { float k = 1.f - 0.7f * u.brakePos * dt; u.vel.x *= k; u.vel.z *= k; }
  u.w += wdot * dt;
  u.q = qintegrate(u.q, u.w, dt);
  if (u.pos.y - gWorld.floorAt(u.pos) < 0.8f && u.alive && gWorld.waterAt(u.pos.x, u.pos.z)) damageUnit(u.id, 9999.f, -1, true);
  u.rotorAng += dt * 36.f * rs;
  u.tailAng += dt * 120.f * rs;
  u.anim.rotor = u.rotorAng; u.anim.tail = u.tailAng; u.anim.throttle = rs; u.anim.ab = 0; u.anim.gear = 1;
  u.ab = 0;
}

// Sharp turn: side thrusters swing the path round quickly while holding the height, so tight bends can be flown.
// Slower is tighter: about 150 m radius at 120 m/s, 400 m at 200 m/s.
static void sharpTurn(Unit& u, float dt, float natural) {
  bool heli = u.kind == K_HELI;
  u.sharpVis += clampf((u.sharpOn ? u.sharp : 0.f) - u.sharpVis, -3.5f * dt, 3.5f * dt);
  if (!u.sharpOn || u.onGround) {                          // a climb or dive already being flown carries on into the turn
    u.sharpVs = u.cPitch * u.vel.y > 0 ? clampf(u.vel.y, -28.f, 28.f) * fabsf(u.cPitch) : 0.f; u.sharpVa = 0; return;
  }
  float v = sqrtf(u.vel.x * u.vel.x + u.vel.z * u.vel.z); if (v < 3.f) return;
  float want = u.sharpVis * (heli ? 0.9f : std::min(0.85f, 95.f / v)) * dt;
  float extra = want > 0 ? clampf(want - natural, 0.f, want) : clampf(want - natural, want, 0.f);
  float c = cosf(extra), s = sinf(extra); V3 o = u.vel;    // heading grows clockwise seen from above
  u.vel.x = o.x * c - o.z * s; u.vel.z = o.x * s + o.z * c;
  u.q = qmul(qaxis(V3(0, 1, 0), -extra), u.q);
  if (heli) return;
  const float w = 1.8f;                                    // the stick still climbs and dives, building up as gently as in normal flight
  u.sharpVa += (w * w * (u.cPitch * 28.f - u.sharpVs) - 2.f * w * u.sharpVa) * dt; u.sharpVs += u.sharpVa * dt;
  u.vel.y += (u.sharpVs - u.vel.y) * sat(dt * 3.f);
  V3 f = norm(norm(u.vel) + V3(0, 0.07f, 0));
  u.q = qslerp(u.q, qmul(qlook(f), qaxis(V3(0, 0, 1), -1.05f * u.sharpVis)), sat(dt * 5.f));
  u.w = u.w * (1.f - sat(dt * 5.f));
  u.fuel = std::max(0.f, u.fuel - aeroFor(u.type).burnMil * fabsf(u.sharpVis) * dt);
}
void stepFlight(Unit& u, float dt) {
  V3 v0 = u.vel;
  float vmaxdt = 1.f / 120.f;
  int n = std::max(1, (int)ceilf(dt / vmaxdt));
  float sdt = dt / n;
  for (int i = 0; i < n && u.alive; i++) {
    if (u.kind == K_HELI) stepHeli(u, sdt); else stepPlane(u, sdt);
  }
  if (u.alive && u.isPlayer) sharpTurn(u, dt, wrapPi(atan2f(u.vel.x, -u.vel.z) - atan2f(v0.x, -v0.z)));
  // cave roofs and arches: rock above, so nothing to land on and no way through
  if (u.alive && u.ai == AI_PLAYER) {
    float L = gModels[u.type].length * 0.42f, S = u.kind == K_HELI ? 0.f : gModels[u.type].span * 0.45f, up = u.kind == K_HELI ? 2.8f : 1.2f;
    V3 pt[5] = {V3(0, up, 0), V3(0, 0, -L), V3(0, up, L), V3(S, 0, 1), V3(-S, 0, 1)};
    for (auto& q : pt) if (gWorld.inRoof(u.pos + qrot(u.q, q))) { addMsg("HIT THE ROCK", 0xFF5050FFu); damageUnit(u.id, 9999.f, -1, true); break; }
  }
  u.agl = u.pos.y - gWorld.floorAt(u.pos);
  u.vspeed = u.vel.y;
}

// ------------------------------------------------------------------ AI / autopilot steering
void aiSteerPlane(Unit& u, V3 dir, float wantSpeed, float aggr, float dt) {
  V3 d = qrot(qconj(u.q), norm(dir));
  float ang = acosf(clampf(-d.z, -1.f, 1.f));
  float rollErr = atan2f(d.x, d.y);
  float roll = clampf(rollErr * 1.6f, -1.f, 1.f);
  float rollOk = sat(1.f - fabsf(rollErr) / 1.6f);
  float pull = clampf(ang * 2.2f * aggr, 0.f, 1.f) * (ang < 0.15f ? 1.f : rollOk);
  if (ang < 0.12f) { roll = clampf(d.x * 4.f, -1.f, 1.f); pull = clampf(d.y * 3.f, -0.6f, 0.6f); }
  u.cRoll = roll; u.cPitch = pull; u.cYaw = clampf(d.x * 0.5f, -0.3f, 0.3f);
  float ds = wantSpeed - u.speed;
  u.cThrottle = clampf(0.6f + ds * 0.02f, 0.25f, 1.f);
  (void)dt;
}
void aiSteerHeli(Unit& u, V3 wantPos, float wantYaw, float maxSpd, float dt) {
  V3 to = wantPos - u.pos;
  V3 hv(to.x, 0, to.z);
  float dh = len(hv);
  V3 want = dh > 1.f ? norm(hv) * std::min(maxSpd, dh * 0.15f) : V3();
  V3 vErr = want - V3(u.vel.x, 0, u.vel.z);
  V3 vbody = qrot(qconj(u.q), vErr);
  u.cPitch = clampf(vbody.z * 0.08f, -1.f, 1.f);
  u.cRoll = clampf(vbody.x * 0.08f, -1.f, 1.f);
  float dy = wantYaw - atan2f(-qfwd(u.q).x, -qfwd(u.q).z);
  u.cYaw = clampf(-wrapPi(dy) * 1.0f, -1.f, 1.f);
  const HeliDef& H = heliFor(u.type);
  float vsErr = clampf((wantPos.y - u.pos.y) * 0.3f, -4.f, 6.f) - u.vel.y;
  u.cColl = clampf(H.hoverColl + vsErr * 0.06f, 0.1f, 1.f);
  (void)dt;
}
V3 gunAim(const Unit& u, const Unit& t) {
  if (hasPowers(u.type)) return t.pos;                     // a laser arrives at once
  float s = dist(t.pos, u.pos) / 900.f;
  for (int i = 0; i < 2; i++) s = len(t.pos + (t.vel - u.vel) * s - u.pos) / 900.f;
  s = std::min(s, 2.2f);
  return t.pos + (t.vel - u.vel) * s + V3(0, 0.5f * 9.81f * s * s, 0);
}
void chaseSteer(Unit& u, const Unit& t, float strength, float dt, float clear) {   // clear: extra height over the ground
  (void)dt;
  float d = dist(t.pos, u.pos);
  V3 want = norm(gunAim(u, t) - u.pos);
  // never into the ground
  float rise = 0;
  for (float s = 1.f; s <= 5.f; s += 1.f) { V3 q = u.pos + u.vel * s; rise = std::max(rise, gWorld.floorAt(q) + (u.kind == K_HELI ? 35.f : 110.f) + clear - q.y); }
  if (rise > 0) { want.y = std::max(want.y, 0.f) + sat(rise / 80.f) * 1.5f; want = norm(want); }
  V3 b = qrot(qconj(u.q), want);                           // x right, y up, -z ahead
  float off = acosf(clampf(-b.z, -1.f, 1.f)), side = atan2f(b.x, -b.z), up = atan2f(b.y, sqrtf(b.x * b.x + b.z * b.z));
  if (u.kind == K_HELI) {
    V3 f = qfwd(u.q);
    float turn = wrapPi(atan2f(want.x, -want.z) - atan2f(f.x, -f.z)), nose = asinf(clampf(f.y, -1.f, 1.f)), high = asinf(clampf(want.y, -1.f, 1.f));
    u.cYaw = clampf(turn * 2.5f, -strength, strength); u.cRoll = 0;
    u.cPitch = fabsf(turn) < 0.5f ? clampf((clampf(high, -0.35f, 0.3f) - nose) * 3.f + clampf(high, -0.35f, 0.3f) * 2.f, -strength, strength) : 0.f;
    u.cColl = clampf(heliFor(u.type).hoverColl + clampf((std::max(t.pos.y, u.pos.y + rise) - u.pos.y) * 0.01f, -0.12f, 0.25f) - u.vel.y * 0.03f, 0.1f, 1.f);
    return;
  }
  // roll until the target is straight above the canopy, then pull; small corrections with the wings near level
  float roll = atan2f(b.x, b.y), bank = asinf(clampf(-qright(u.q).y, -1.f, 1.f));
  float big = smooth(0.05f, 0.16f, off);
  u.cRoll = clampf(mixf(-bank * 1.2f + side * 6.f, roll * 1.5f, big), -strength, strength);
  float lined = big > 0.5f ? sat((cosf(roll) - 0.3f) / 0.5f) : 1.f;
  float level = 1.f / std::max(0.45f, cosf(bank)) - 1.f;   // hold height in a bank
  u.cPitch = clampf(up * (big > 0.5f ? 5.f : 9.f) * lined + level * 0.1f * (1.f - big), -0.3f * strength, strength);
  u.cYaw = clampf(side * 4.f * (1.f - big), -strength, strength);
  // slow enough to turn well, fast enough to catch up
  float corner = u.type == M_A10 ? 135.f : 210.f;
  float spd = off > 0.45f ? corner : (d > 1200.f ? 330.f : clampf(len(t.vel) + (d - 350.f) * 0.12f, 120.f, 300.f));
  u.cThrottle = clampf(0.6f + (spd - u.speed) * 0.02f, 0.05f, 1.f);
}
void autopilotStep(Unit& u, float alt, float hdg, float spd, float dt) {
  (void)dt;
  if (u.kind == K_HELI) {
    V3 fwd = qfwd(u.q);
    float cur = atan2f(fwd.x, -fwd.z);
    float hv = wrapPi(hdg - cur);
    u.cYaw = clampf(hv * 1.2f, -1.f, 1.f);
    u.cRoll = 0;
    u.cPitch = clampf((spd - u.speed) * 0.04f, -0.6f, 0.5f) * -1.f;
    const HeliDef& H = heliFor(u.type);
    u.cColl = clampf(H.hoverColl + clampf((alt - u.pos.y) * 0.3f, -4.f, 4.f) * 0.06f - u.vel.y * 0.06f, 0.1f, 1.f);
    return;
  }
  V3 fwd = qfwd(u.q);
  float cur = atan2f(fwd.x, -fwd.z);
  float hv = wrapPi(hdg - cur);
  V3 dirH(sinf(hdg), 0, -cosf(hdg));
  float climb = clampf((alt - u.pos.y) * 0.04f, -0.25f, 0.3f);
  V3 dir = norm(V3(dirH.x, climb, dirH.z));
  // turn gently toward heading
  float bankWant = clampf(hv * 1.5f, -0.9f, 0.9f);
  V3 right = qright(u.q);
  float bank = asinf(clampf(-right.y, -1.f, 1.f));
  u.cRoll = clampf((bankWant - bank) * 2.5f, -1.f, 1.f);
  float vs = u.vel.y;
  float want = clampf((alt - u.pos.y) * 0.05f, -8.f, 10.f);
  float cosb = std::max(cosf(bank), 0.5f);
  u.cPitch = clampf((want - vs) * 0.05f + (1.f / cosb - 1.f) * 0.5f, -0.5f, 0.5f);
  u.cYaw = 0;
  u.cThrottle = clampf(0.55f + (spd - u.speed) * 0.02f, 0.2f, 0.95f);
  (void)dir;
}
