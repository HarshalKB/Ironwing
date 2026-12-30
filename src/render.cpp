#include "progress.h"
#include "render.h"
#include "post.h"
#include <cstdio>

Camera gCam;
float gLookYaw = 0, gLookPitch = 0;
float gOrbitYaw = 0.6f, gOrbitPitch = 0.25f, gOrbitDist = 1.f;

static Shader sPart;
static GLuint sPartVao = 0, sPartVbo = 0;
static std::vector<float> sBufS, sBufA;
static V3 sSmoothPos;
static Q sSmoothQ;
static bool sCamInit = false;

static const char* PART_VS = R"GLSL(
layout(location=0) in vec4 aPS;   // xyz pos, w size
layout(location=1) in vec4 aCol;
uniform int uAdd;
out vec2 vUV; out vec4 vCol;
void main() {
  vec2 c = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1)) * 2.0 - 1.0;
  vUV = c; vCol = aCol;
  vec3 r = normalize(uCamR.xyz), u = normalize(uCamU.xyz);
  vec3 p = aPS.xyz - uCam.xyz + (r * c.x + u * c.y) * aPS.w;
  gl_Position = uVP * vec4(p, 1.0);
}
)GLSL";
static const char* PART_FS = R"GLSL(
in vec2 vUV; in vec4 vCol; uniform int uAdd; out vec4 oc;
void main() {
  float r = length(vUV);
  if (r > 1.0) discard;
  float a = smoothstep(1.0, 0.1, r);
  a *= 0.8 + 0.2 * sin(vUV.x * 9.0 + vUV.y * 7.0 + vCol.a * 40.0);
  if (uAdd == 1) oc = vec4(vCol.rgb * a * vCol.a, a * vCol.a);
  else {
    vec3 lit = vCol.rgb * (uSunCol.rgb * 0.25 + uSkyHor.rgb * 0.7);
    oc = vec4(lit, a * vCol.a);
  }
}
)GLSL";

void renderInit() {
  makeShader(sPart, "particles", PART_VS, PART_FS);
  glGenVertexArrays(1, &sPartVao);
  glGenBuffers(1, &sPartVbo);
  glBindVertexArray(sPartVao);
  glBindBuffer(GL_ARRAY_BUFFER, sPartVbo);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)0); glVertexAttribDivisor(0, 1);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16); glVertexAttribDivisor(1, 1);
  glBindVertexArray(0);
}

const char* gViewNames[NUM_VIEWS] = {"COCKPIT", "COCKPIT (CLEAN)", "CHASE", "CLOSE CHASE", "ORBIT", "TOWER / FLYBY", "WINGTIP"};
static V3 sTowerPos; static float sTowerT = 99.f; static bool sTowerInit = false;

static void chaseCam(Unit* u, Model& M, float dt, float distMul, float lift) {
  float D = (M.length * 1.35f + 6.f) * distMul;
  V3 fwd = qfwd(u->q);
  V3 vdir = u->speed > 5.f ? norm(u->vel) : fwd;
  V3 back = norm(fwd * 0.55f + vdir * 0.45f);
  V3 want = u->pos - back * D + qup(u->q) * (D * 0.17f * lift) + V3(0, D * 0.08f * lift, 0);
  Q wq = qlook(u->pos + fwd * (D * 0.6f) - want, qup(u->q) * 0.35f + V3(0, 0.65f, 0));
  wq = qmul(qaxis(V3(0, 1, 0), gLookYaw), wq);
  V3 wantOff = want - u->pos;
  if (!sCamInit) { sSmoothPos = wantOff; sSmoothQ = wq; sCamInit = true; }
  sSmoothPos = sSmoothPos + (wantOff - sSmoothPos) * (1.f - expf(-dt * 7.f));   // smoothed offset from the aircraft (no lag at speed)
  sSmoothQ = qslerp(sSmoothQ, wq, 1.f - expf(-dt * 5.f));
  gCam.pos = u->pos + sSmoothPos; gCam.q = sSmoothQ;
  gCam.fov = (distMul < 1.f ? 68.f : 62.f) * DEG;
}

void updateCamera(float dt, bool menuOrbit, float time) {
  Unit* u = playerUnit();
  if (menuOrbit || !u) {
    Unit* p = U(G.player);
    V3 c = p ? p->pos : (G.bases.empty() ? V3() : G.bases[0].pos);
    float R = (p ? gModels[p->type].length : 15.f) * 1.7f * gOrbitDist;
    float a = gOrbitYaw + time * 0.12f;
    gCam.pos = c + V3(sinf(a) * cosf(gOrbitPitch) * R, sinf(gOrbitPitch) * R + 1.5f, cosf(a) * cosf(gOrbitPitch) * R);
    gCam.pos.y = std::max(gCam.pos.y, gWorld.groundAt(gCam.pos.x, gCam.pos.z) + 1.5f);
    gCam.q = qlook(c + V3(0, 1.2f, 0) - gCam.pos);
    gCam.fov = 50.f * DEG;
    sCamInit = false; sTowerInit = false;
    return;
  }
  Model& M = gModels[u->type];
  int view = G.view;
  static float zoom = 0; zoom += ((G.scope ? 1.f : 0.f) - zoom) * sat(dt * 10.f);
  if (G.scope) {                                           // looks from the gun along the nose
    gCam.pos = u->pos + qrot(u->q, M.muzzle.z < -1.f ? M.muzzle : V3(0, 0, -M.length * 0.5f)); gCam.q = u->q; gCam.fov = mixf(68.f, 20.f, zoom) * DEG;
    sCamInit = false; sTowerInit = false;
    return;
  }
  if (!M.hasCockpit && view <= 1) view = 2;
  if (view != 2 && view != 3) sCamInit = false;
  if (view != 5) sTowerInit = false;
  if (view <= 1) {
    V3 eye = u->pos + qrot(u->q, M.eye);
    Q look = qmul(qaxis(V3(0, 1, 0), gLookYaw), qaxis(V3(1, 0, 0), gLookPitch));
    gCam.q = qmul(u->q, look);
    gCam.pos = eye;
    gCam.fov = 68.f * DEG;
    float sh = G.shake * 0.15f;
    if (sh > 0) gCam.pos += V3(Rng((uint64_t)(time * 1000)).range(-sh, sh), Rng((uint64_t)(time * 1700)).range(-sh, sh), 0);
  } else if (view == 2) {
    chaseCam(u, M, dt, 1.f, 1.f);
  } else if (view == 3) {
    chaseCam(u, M, dt, 0.55f, 0.5f);
  } else if (view == 4) {
    float R = M.length * 1.8f * gOrbitDist;
    V3 c = u->pos;
    gCam.pos = c + V3(sinf(gOrbitYaw) * cosf(gOrbitPitch) * R, sinf(gOrbitPitch) * R, cosf(gOrbitYaw) * cosf(gOrbitPitch) * R);
    gCam.q = qlook(c - gCam.pos);
    gCam.fov = 55.f * DEG;
  } else if (view == 5) {
    // stationary camera that waits ahead of the aircraft and tracks it with a zoom lens
    V3 fwd = qfwd(u->q);
    V3 trav = u->speed > 15.f ? norm(u->vel) : fwd;
    V3 rel = u->pos - sTowerPos;
    bool passed = sTowerInit && dot(rel, trav) > 250.f && sTowerT > 4.f;
    if (!sTowerInit || sTowerT > 30.f || dist(u->pos, sTowerPos) > 3200.f || passed) {
      float ahead = clampf(u->speed * 4.f, 100.f, 900.f);
      V3 side = norm(cross(trav, V3(0, 1, 0)));
      V3 g = u->pos + trav * ahead + side * (60.f + ahead * 0.06f);
      float gh = gWorld.groundAt(g.x, g.z);
      g.y = u->agl < 40.f ? gh + 3.f : std::max(gh + 4.f, std::min(u->pos.y - 20.f, gh + 80.f));
      sTowerPos = g; sTowerT = 0; sTowerInit = true;
    }
    sTowerT += dt;
    gCam.pos = sTowerPos;
    V3 to = u->pos - sTowerPos;
    gCam.q = qlook(to);
    float d = std::max(len(to), 20.f);
    gCam.fov = clampf(2.f * atanf(M.length * 1.6f / d), 5.f * DEG, 62.f * DEG);
  } else {
    // wingtip camera: rigidly attached beside the right wing, looking toward the nose
    V3 off = V3(M.span * 0.5f + 11.f, 1.8f, M.length * 0.3f);
    gCam.pos = u->pos + qrot(u->q, off);
    gCam.q = qlook(u->pos + qfwd(u->q) * (M.length * 0.1f) - gCam.pos, qup(u->q));
    gCam.fov = 62.f * DEG;
  }
  if (view <= 3) gCam.fov += u->boostVis * 13.f * DEG;
  float gh = gWorld.floorAt(gCam.pos) + 1.0f, rb, rt;
  if (gCam.pos.y < gh) gCam.pos.y = gh;
  if (gWorld.roofAt(gCam.pos.x, gCam.pos.z, rb, rt) && u->pos.y < rb + 2.f && gCam.pos.y > rb - 2.f && gCam.pos.y < rt) gCam.pos.y = std::max(rb - 2.f, gh);   // under the cave roof
  if (view >= 2 && gWorld.heightAt(u->pos.x, u->pos.z) < u->pos.y) {      // beside a cliff: come closer to the aircraft rather than look from inside the rock
    V3 off = gCam.pos - u->pos;
    for (float k = 1.f; k > 0.2f; k -= 0.1f) { V3 q = u->pos + off * k; if (!gWorld.solidAt(q - V3(0, 0.9f, 0)) || k < 0.25f) { if (k < 0.99f) gCam.pos = q; break; } }
  }
  if (G.shake > 0 && view >= 2) gCam.pos += V3(Rng((uint64_t)(time * 900)).range(-1, 1), Rng((uint64_t)(time * 1300)).range(-1, 1), 0) * G.shake * 0.6f;
}

bool projectToScreen(V3 w, float& x, float& y, int W, int H) {
  V3 rel = w - gCam.pos;
  const float* m = gEnv.VP;
  float cx = m[0] * rel.x + m[4] * rel.y + m[8] * rel.z + m[12];
  float cy = m[1] * rel.x + m[5] * rel.y + m[9] * rel.z + m[13];
  float cw = m[3] * rel.x + m[7] * rel.y + m[11] * rel.z + m[15];
  if (cw <= 0.01f) return false;
  x = (cx / cw * 0.5f + 0.5f) * W;
  y = (1.f - (cy / cw * 0.5f + 0.5f)) * H;
  return true;
}
bool projectDir(V3 dir, float& x, float& y, int W, int H) { return projectToScreen(gCam.pos + dir * 1000.f, x, y, W, H); }

static void flushParticles(bool additive) {
  std::vector<float>& buf = additive ? sBufA : sBufS;
  if (buf.empty()) return;
  glBindVertexArray(sPartVao);
  glBindBuffer(GL_ARRAY_BUFFER, sPartVbo);
  glBufferData(GL_ARRAY_BUFFER, buf.size() * 4, buf.data(), GL_STREAM_DRAW);
  sPart.i1("uAdd", additive ? 1 : 0);
  glBlendFunc(additive ? GL_ONE : GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
  glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)(buf.size() / 8));
}

static void drawParticles() {
  sBufS.clear(); sBufA.clear();
  for (auto& p : G.parts) {
    if (!p.alive) continue;
    float t = 1.f - p.life / p.maxLife;
    float c[4];
    for (int i = 0; i < 4; i++) c[i] = mixf(p.c0[i], p.c1[i], t);
    std::vector<float>& b = p.type == 1 ? sBufA : sBufS;
    float a = p.type == 1 ? c[3] : c[3] * smooth(0.f, 0.08f, t);
    b.push_back(p.pos.x - gCam.pos.x + gCam.pos.x); b.push_back(p.pos.y); b.push_back(p.pos.z); b.push_back(p.size);
    b.push_back(c[0]); b.push_back(c[1]); b.push_back(c[2]); b.push_back(a);
  }
  sPart.use();
  glEnable(GL_BLEND);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  flushParticles(false);
  flushParticles(true);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

static void storeModels(const Unit& u, std::vector<int>& out) {
  (void)u; (void)out;
}

void renderScene(float time, int W, int H) {
  (void)W; (void)H;
  float aspect = (float)gPost.rw / gPost.rh;
  setCameraEnv(gCam.pos, gCam.q, gCam.fov, aspect, time);
  gEnv.misc[2] = 0;
  // cloud immersion
  Unit* pu = playerUnit();
  if (pu) {
    float dy = fabsf(gCam.pos.y - gWorld.atmo.cloudAlt);
    if (dy < 90.f) {
      float d = gWorld.cloudDensityAt(gCam.pos.x, gCam.pos.z, time);
      float thr = 1.f - gWorld.atmo.cloudCover;
      float inside = smooth(thr, thr + 0.2f, d) * (1.f - dy / 90.f);
      gEnv.misc[2] = inside * 0.85f;
    }
  }
  gEnv.misc2[3] = 0;
  envUpload();
  gPost.beginScene();
  gWorld.drawTerrain();
  gWorld.drawRoofs();
  gWorld.drawTrees();
  // models
  modelsBegin();
  V3 cp = gCam.pos;
  for (auto& d : G.decor) {
    if (dist2d(d.center, cp) > 14000.f + d.radius) continue;
    drawMeshRel(d.mesh, V3() - cp, Q());
  }
  V3 sun = norm(gWorld.atmo.sunDir);
  for (auto& u : G.units) {
    if (!u.alive && !u.wreck) continue;
    if (!u.visible || (G.scope && u.id == G.player)) continue;
    float d = dist(u.pos, cp);
    float far = isAircraft(u) ? 30000.f : 9000.f;
    if (d > far) continue;
    if (d > 600.f && d > 220.f * gDefs[u.type].radius && !(u.team == T_ENEMY && d < 5000.f)) continue;   // tiny on screen
    Anim a = u.anim;
    bool pl = u.id == G.player;
    a.cockpitView = pl && G.view <= 1 && gModels[u.type].hasCockpit;
    V3 tint(1, 1, 1);
    if (isAircraft(u) && !gWorld.caves.empty()) tint = tint * (1.f - 0.65f * gWorld.darkAt(u.pos));
    float dmg = 1.f - u.hp / u.maxHp;
    if (u.wreck) { tint = V3(0.25f, 0.22f, 0.2f); dmg = 1; }
    if (u.team == T_FRIEND && !isAircraft(u) && u.type != M_PILOT) tint = V3(0.95f, 1.0f, 0.95f);
    drawModel(u.type, u.pos - cp, u.q, a, tint, dmg);
    if (a.cockpitView && G.view == 0) drawMeshRel(gModels[u.type].cockpit, u.pos - cp, u.q, V3(1, 1, 1), 1.f, 1.f);
  }
  drawCrystals(cp, time);
  for (auto& pr : G.projs) {
    if (pr.kind == PK_BULLET || dist(pr.pos, cp) > 3000.f) continue;
    Anim a;
    drawModel(pr.kind == PK_BOMB ? M_BOMB : M_AIM9, pr.pos - cp, pr.q, a);
  }
  modelsEnd();
  // blob shadows
  for (auto& u : G.units) {
    if (!u.alive || !u.visible || !isAircraft(u)) continue;
    float agl = u.pos.y - gWorld.floorAt(u.pos);
    if (agl > 1500.f || gWorld.darkAt(u.pos) > 0.2f || dist(u.pos, cp) > 15000.f) continue;
    V3 sp = u.pos - sun * (agl / std::max(sun.y, 0.25f));
    float gy = gWorld.floorAt(V3(sp.x, u.pos.y, sp.z));
    sp.y = gy + 0.35f;
    V3 f = qfwd(u.q);
    float yaw = atan2f(f.x, f.z) + PI;
    float al = 0.45f * sat(1.f - agl / 1400.f) * (gWorld.atmo.night > 0.5f ? 0.2f : 1.f);
    Model& M = gModels[u.type];
    drawBlobShadow(sp - cp, yaw, M.length * 0.5f * (1.f + agl * 0.0006f), M.span * 0.5f, al);
  }
  gWorld.drawWater();
  gWorld.drawSky();
  gWorld.drawClouds();
  drawModelGlow();
  for (auto& u : G.units) {
    if (!u.alive || !u.visible) continue;
    if (u.beamOn) {
      V3 a = u.pos + qrot(u.q, gModels[u.type].muzzle) - cp, b = u.beamEnd - cp, d = b - a;
      float gap = len(a + d * sat(-dot(a, d) / std::max(len2(d), 1.f)));   // never thinner than about a pixel
      drawBeam(a, b, std::max(0.10f, gap * 0.0012f), V3(2.6f, 0.25f, 0.9f));
    }
    bool inside = u.id == G.player && (G.scope || (G.view <= 1 && gModels[u.type].hasCockpit));
    if (u.shieldVis > 0.02f && !inside && dist(u.pos, cp) < 6000.f) {
      Model& M = gModels[u.type];
      drawShield(u.pos - cp, u.q, V3(M.span * 0.60f, 3.6f, M.length * 0.62f) * (0.8f + 0.2f * u.shieldVis), V3(0.25f, 0.9f, 1.6f) * u.shieldVis, u.shieldHit, time);
    }
  }
  drawParticles();
  (void)storeModels;
}
