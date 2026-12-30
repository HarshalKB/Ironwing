#include "progress.h"
#include "ui.h"
#include "mp.h"
#include "mpui.h"
#include "render.h"
#include <cstdio>
#include <sstream>

static uint32_t HG = RGBA(90, 255, 120), HGD = RGBA(90, 255, 120, 110);   // display colour: green, or cyan in the X-77
static const uint32_t HY = RGBA(255, 210, 70);
static const uint32_t HR = RGBA(255, 70, 60);

static float sU = 1.f;   // ui scale (H / 1080)

static float spdVal(float ms) { return gSet.metric ? ms * 3.6f : ms * 1.9438f; }
static float trueHdg(float local) { float h = fmodf(local / DEG, 360.f); return h < 0 ? h + 360.f : h; }   // compass degrees
static float altVal(float m) { return gSet.metric ? m : m * 3.2808f; }

void drawWrapped(const std::string& s, float x, float y, float w, float size, uint32_t col) {
  std::istringstream is(s);
  std::string word, line;
  float yy = y;
  while (is >> word) {
    std::string t = line.empty() ? word : line + " " + word;
    if (gUi.width(t.c_str(), size) > w && !line.empty()) {
      D2::text(gUi, line.c_str(), x, yy, size, col);
      yy += size * 1.3f; line = word;
    } else line = t;
  }
  if (!line.empty()) D2::text(gUi, line.c_str(), x, yy, size, col);
}
float wrappedHeight(const std::string& s, float w, float size) {
  std::istringstream is(s);
  std::string word, line;
  int n = 1;
  while (is >> word) {
    std::string t = line.empty() ? word : line + " " + word;
    if (gUi.width(t.c_str(), size) > w && !line.empty()) { n++; line = word; } else line = t;
  }
  return n * size * 1.3f;
}

// project a world direction (from aircraft) onto the screen
static bool dirScreen(V3 d, int W, int H, float& x, float& y) { return projectDir(d, x, y, W, H); }

static V3 hdgDir(float hdg, float pitch) { return V3(sinf(hdg) * cosf(pitch), sinf(pitch), -cosf(hdg) * cosf(pitch)); }

static void tapeVert(float cx, float cy, float h, float val, float step, float minorEvery, bool leftSide, const char* fmtLabel, uint32_t col) {
  float pxPer = 2.1f * sU;     // pixels per unit scaled by step
  (void)pxPer;
  float unitPx = h / (step * 8.f);   // visible: 8 steps tall
  D2::clip((int)(cx - 70 * sU), (int)(cy - h * 0.5f), (int)(140 * sU), (int)h);
  float base = floorf(val / (step * 0.2f)) * (step * 0.2f);
  for (int i = -22; i <= 22; i++) {
    float v = base + i * step * 0.2f;
    float y = cy - (v - val) * unitPx;
    if (y < cy - h * 0.5f - 10 || y > cy + h * 0.5f + 10) continue;
    bool major = fabsf(fmodf(v + 100000.f * step, step)) < step * 0.05f || fabsf(fmodf(v + 100000.f * step, step) - step) < step * 0.05f;
    float tl = major ? 16.f * sU : 8.f * sU;
    float xa = leftSide ? cx + 10 * sU : cx - 10 * sU, xb = leftSide ? xa - tl : xa + tl;
    D2::line(xa, y, xb, y, 2.f * sU, col);
    if (major) {
      char b[32]; snprintf(b, sizeof b, fmtLabel, v);
      D2::text(gHud, b, leftSide ? xb - 6 * sU : xb + 6 * sU, y - 9 * sU, 18 * sU, col, leftSide ? 2 : 0);
    }
  }
  D2::noclip();
  (void)minorEvery;
}

// Rates the ground a gear-down jet is about to land on: the ~900 m of rollout past the projected touchdown point.
static void hudLandingGround(const Unit& u, float cx, float y) {
  if (u.wantLift || u.onGround || u.gearPos < 0.5f || u.agl > 500.f || u.vspeed > 1.f) return;
  float vh = sqrtf(u.vel.x * u.vel.x + u.vel.z * u.vel.z);
  if (vh < 20.f) return;
  int nb = navBase();   // lined up with a runway: the approach guidance takes over
  if (nb >= 0) { Approach a = runwayApproach(u, G.bases[nb]); if (a.active && fabsf(a.loc) < 3.f * DEG) return; }
  V3 dir(u.vel.x / vh, 0, u.vel.z / vh);
  // march down the current flight path to where it meets the ground
  float slope = std::min(u.vspeed / vh, -0.03f), d = 0;
  while (d < 8000.f && u.pos.y + slope * d > gWorld.groundAt(u.pos.x + dir.x * d, u.pos.z + dir.z * d) + 2.f) d += 25.f;
  if (d >= 8000.f) return;
  float minNy = 1.f; bool water = false, paved = true;
  for (float s = 0; s <= 900.f; s += 25.f) {
    float x = u.pos.x + dir.x * (d + s), z = u.pos.z + dir.z * (d + s);
    if (gWorld.heightAt(x, z) < 0.5f) water = true;
    if (s < 300.f && !gWorld.pavedAt(x, z)) paved = false;
    minNy = std::min(minNy, gWorld.normalAt(x, z).y);
  }
  float deg = acosf(std::min(minNy, 1.f)) / DEG;
  const char* t = "GROUND AHEAD: GOOD"; uint32_t c = HG;
  if (water) { t = "GROUND AHEAD: WATER"; c = HR; }
  else if (deg > 10.f) { t = "GROUND AHEAD: TOO STEEP"; c = HR; }
  else if (deg > 6.f) { t = "GROUND AHEAD: ROUGH"; c = HY; }
  else if (paved) return;
  D2::text(gHud, t, cx, y, 22 * sU, c, 1);
}

static void hudPlane(Unit& u, int W, int H, float time) {
  float cx = W * 0.5f, cy = H * 0.5f;
  if (u.onGround && !playerTipped() && !u.wantLift && u.speed < 40.f && u.throttle < 0.5f && fmodf(time, 1.2f) < 0.8f) {
    D2::text(gUi, "HOLD SHIFT (or press Z) FOR THROTTLE", cx, cy + 110 * sU, 34 * sU, HY, 1);
    D2::text(gUi, "At about 80 m/s (155 kt) hold S / Down to lift off, then press G to raise the gear", cx, cy + 156 * sU, 22 * sU, RGBA(255, 255, 255), 1);
  }
  V3 fwd = qfwd(u.q);
  float hdg = atan2f(fwd.x, -fwd.z);
  float pitch = asinf(clampf(fwd.y, -1.f, 1.f));
  // pitch ladder
  float px, py;
  for (int p = -80; p <= 80; p += 5) {
    if (p == 0) continue;
    float th = p * DEG;
    float x0, y0, x1, y1, x2, y2, x3, y3;
    float s0 = 3.f * DEG, s1 = 10.f * DEG;
    bool ok = dirScreen(hdgDir(hdg - s1, th), W, H, x0, y0) && dirScreen(hdgDir(hdg - s0, th), W, H, x1, y1) &&
              dirScreen(hdgDir(hdg + s0, th), W, H, x2, y2) && dirScreen(hdgDir(hdg + s1, th), W, H, x3, y3);
    if (!ok) continue;
    if (p % 10 != 0) { // short minor
      D2::line(x1, y1, x0 * 0.5f + x1 * 0.5f, y0 * 0.5f + y1 * 0.5f, 1.5f * sU, HGD);
      D2::line(x2, y2, x3 * 0.5f + x2 * 0.5f, y3 * 0.5f + y2 * 0.5f, 1.5f * sU, HGD);
      continue;
    }
    uint32_t c = p < 0 ? HY : HG;
    D2::line(x0, y0, x1, y1, 2.f * sU, c); D2::line(x2, y2, x3, y3, 2.f * sU, c);
    float tick = (p > 0 ? 1.f : -1.f) * 10.f * sU;
    D2::line(x0, y0, x0, y0 + tick, 2.f * sU, c); D2::line(x3, y3, x3, y3 + tick, 2.f * sU, c);
    char b[8]; snprintf(b, sizeof b, "%d", abs(p));
    D2::text(gHud, b, x0 - 8 * sU, y0 - 9 * sU, 16 * sU, c, 2); D2::text(gHud, b, x3 + 8 * sU, y3 - 9 * sU, 16 * sU, c, 0);
  }
  // horizon line
  {
    float xl, yl, xr, yr;
    if (dirScreen(hdgDir(hdg - 40 * DEG, 0), W, H, xl, yl) && dirScreen(hdgDir(hdg + 40 * DEG, 0), W, H, xr, yr)) {
      float xa, ya, xb, yb;
      if (dirScreen(hdgDir(hdg - 5 * DEG, 0), W, H, xa, ya) && dirScreen(hdgDir(hdg + 5 * DEG, 0), W, H, xb, yb)) {
        D2::line(xl, yl, xa, ya, 2.f * sU, HG); D2::line(xb, yb, xr, yr, 2.f * sU, HG);
      }
    }
  }
  // boresight (aircraft nose)
  if (dirScreen(fwd, W, H, px, py)) {
    D2::circle(px, py, 3.f * sU, 1.5f * sU, HG, 12);
    D2::line(px - 22 * sU, py, px - 8 * sU, py, 2 * sU, HG); D2::line(px + 8 * sU, py, px + 22 * sU, py, 2 * sU, HG);
    D2::line(px, py - 8 * sU, px, py - 18 * sU, 2 * sU, HG);
  }
  // flight path marker
  if (u.speed > 8.f && dirScreen(norm(u.vel), W, H, px, py)) {
    D2::circle(px, py, 10 * sU, 2.f * sU, HG, 20);
    D2::line(px - 26 * sU, py, px - 10 * sU, py, 2 * sU, HG); D2::line(px + 10 * sU, py, px + 26 * sU, py, 2 * sU, HG);
    D2::line(px, py - 10 * sU, px, py - 22 * sU, 2 * sU, HG);
  }
  // heading tape
  float tw = 520 * sU, ty = 40 * sU;
  D2::clip((int)(cx - tw * 0.5f), 0, (int)tw, (int)(ty + 40 * sU));
  float hd = trueHdg(hdg);
  float pxd = 5.2f * sU;
  for (int i = -60; i <= 60; i++) {
    float v = floorf(hd) + i;
    float x = cx + (v - hd) * pxd;
    int iv = ((int)v % 360 + 360) % 360;
    if (iv % 5) continue;
    bool maj = iv % 10 == 0;
    D2::line(x, ty + 22 * sU, x, ty + (maj ? 6.f : 14.f) * sU, 2 * sU, HG);
    if (iv % 30 == 0) {
      const char* nm[] = {"N", "", "", "E", "", "", "S", "", "", "W", "", ""};
      char b[8];
      if (iv % 90 == 0) snprintf(b, sizeof b, "%s", nm[iv / 30]); else snprintf(b, sizeof b, "%02d", iv / 10);
      D2::text(gHud, b, x, ty - 22 * sU, 18 * sU, HG, 1);
    }
  }
  D2::noclip();
  D2::line(cx, ty + 30 * sU, cx - 7 * sU, ty + 40 * sU, 2 * sU, HG); D2::line(cx, ty + 30 * sU, cx + 7 * sU, ty + 40 * sU, 2 * sU, HG);
  D2::textf(gHud, cx, ty + 42 * sU, 20 * sU, HG, 1, "%03d", (int)(hd + 0.5f) % 360);
  // speed & alt tapes
  float th = 360 * sU;
  float sx = cx - 440 * sU, ax = cx + 440 * sU;
  float spd = spdVal(u.speed), alt = altVal(u.pos.y);
  tapeVert(sx, cy, th, spd, 50.f, 10.f, true, "%.0f", HG);
  tapeVert(ax, cy, th, alt, gSet.metric ? 100.f : 500.f, 100.f, false, "%.0f", HG);
  D2::rect(sx - 64 * sU, cy - 15 * sU, 58 * sU, 30 * sU, 2 * sU, HG);
  D2::textf(gHud, sx - 35 * sU, cy - 12 * sU, 24 * sU, HG, 1, "%.0f", spd);
  D2::rect(ax + 6 * sU, cy - 15 * sU, 76 * sU, 30 * sU, 2 * sU, HG);
  D2::textf(gHud, ax + 44 * sU, cy - 12 * sU, 24 * sU, HG, 1, "%.0f", alt);
  D2::textf(gHud, sx - 8 * sU, cy + th * 0.5f + 10 * sU, 18 * sU, HG, 2, "M %.2f", u.mach);
  D2::textf(gHud, sx - 8 * sU, cy + th * 0.5f + 32 * sU, 18 * sU, HG, 2, "G %.1f", u.gload);
  D2::textf(gHud, ax + 8 * sU, cy + th * 0.5f + 10 * sU, 18 * sU, HG, 0, "AGL %.0f", altVal(u.agl));
  D2::textf(gHud, ax + 8 * sU, cy + th * 0.5f + 32 * sU, 18 * sU, u.vspeed < -12 ? HY : HG, 0, "VS %+.0f", (gSet.metric ? u.vspeed : u.vspeed * 196.85f));
  D2::textf(gHud, sx - 8 * sU, cy - th * 0.5f - 28 * sU, 18 * sU, HG, 2, "AOA %.1f", u.alpha / DEG);
  // throttle / systems bottom left
  float bx = 60 * sU, by = H - 200 * sU;
  D2::textf(gHud, bx, by, 20 * sU, HG, 0, "THR %3d%%%s", (int)(u.throttle * 100), u.ab > 0.5f ? " AB" : "");
  D2::textf(gHud, bx, by + 24 * sU, 20 * sU, HG, 0, "FUEL %d kg", (int)u.fuel);
  D2::textf(gHud, bx, by + 48 * sU, 20 * sU, u.gearPos > 0.5f ? HY : HG, 0, "GEAR %s", u.gearPos > 0.98f ? "DOWN" : (u.gearPos < 0.02f ? "UP" : "..."));
  D2::textf(gHud, bx, by + 72 * sU, 20 * sU, HG, 0, "FLAPS %s%s", u.flaps ? "OUT" : "UP", u.brake ? "  BRAKE" : "");
  D2::textf(gHud, bx, by + 96 * sU, 20 * sU, u.assist ? HG : HY, 0, "FBW %s", u.assist ? "ON" : "OFF");
  if (G.autopilot) D2::textf(gHud, bx, by + 120 * sU, 20 * sU, HG, 0, "AUTOPILOT");
  hudLandingGround(u, cx, cy + 118 * sU);
  // warnings
  float wy = cy + 150 * sU;
  bool blink = fmodf(time, 0.5f) < 0.3f;
  if (u.stalled && !u.onGround && blink) { D2::text(gHud, "STALL", cx, wy, 40 * sU, HR, 1); wy += 44 * sU; }
  if (!u.onGround && u.agl < 400.f && u.vspeed < -u.agl * 0.35f && blink) { D2::text(gHud, "PULL UP", cx, wy, 40 * sU, HR, 1); wy += 44 * sU; }
  if (!u.onGround && u.agl < 250.f && u.gearPos < 0.5f && u.speed < 90.f && blink) { D2::text(gHud, "GEAR", cx, wy, 30 * sU, HY, 1); wy += 36 * sU; }
  if (u.fuel < 400.f && u.fuel > 0 && blink) { D2::text(gHud, "FUEL LOW", cx, wy, 28 * sU, HY, 1); wy += 34 * sU; }
  if (u.fuel <= 0 && blink) { D2::text(gHud, "FLAMEOUT", cx, wy, 34 * sU, HR, 1); wy += 40 * sU; }
  if (u.hp < u.maxHp * 0.35f && blink) { D2::text(gHud, "DAMAGE", cx, wy, 28 * sU, HR, 1); wy += 34 * sU; }
}

static void hudHeli(Unit& u, int W, int H, float time) {
  float cx = W * 0.5f, cy = H * 0.5f;
  if (u.onGround && !playerTipped() && u.coll < 0.55f && fmodf(time, 1.2f) < 0.8f) {
    D2::text(gUi, "HOLD SHIFT TO RAISE COLLECTIVE AND LIFT OFF", cx, cy + 110 * sU, 34 * sU, HY, 1);
    D2::text(gUi, "Wait for ROTOR 100% first. W/S pitch, A/D roll, Q/E yaw", cx, cy + 156 * sU, 22 * sU, RGBA(255, 255, 255), 1);
  }
  V3 fwd = qfwd(u.q);
  float hdg = atan2f(fwd.x, -fwd.z);
  float pitch = asinf(clampf(fwd.y, -1.f, 1.f));
  (void)pitch;
  float px, py;
  // small horizon ladder
  for (int p = -30; p <= 30; p += 10) {
    float th = p * DEG, x0, y0, x1, y1;
    if (!dirScreen(hdgDir(hdg - 8 * DEG, th), W, H, x0, y0) || !dirScreen(hdgDir(hdg + 8 * DEG, th), W, H, x1, y1)) continue;
    uint32_t c = p == 0 ? HG : (p < 0 ? HY : HGD);
    if (p == 0) D2::line(x0, y0, x1, y1, 2.f * sU, c);
    else { float xm = (x0 + x1) * 0.5f, ym = (y0 + y1) * 0.5f; D2::line(x0, y0, xm * 0.6f + x0 * 0.4f, ym * 0.6f + y0 * 0.4f, 2 * sU, c); D2::line(x1, y1, xm * 0.6f + x1 * 0.4f, ym * 0.6f + y1 * 0.4f, 2 * sU, c); }
  }
  if (dirScreen(fwd, W, H, px, py)) {
    D2::circle(px, py, 4 * sU, 1.5f * sU, HG, 12);
    D2::line(px - 28 * sU, py, px - 10 * sU, py, 2 * sU, HG); D2::line(px + 10 * sU, py, px + 28 * sU, py, 2 * sU, HG);
  }
  float hsp = sqrtf(u.vel.x * u.vel.x + u.vel.z * u.vel.z);
  if (hsp > 3.f && dirScreen(norm(u.vel), W, H, px, py)) D2::circle(px, py, 11 * sU, 2 * sU, HG, 20);
  // heading
  float hd = trueHdg(hdg);
  float ty = 40 * sU;
  D2::textf(gHud, cx, ty, 26 * sU, HG, 1, "%03d", (int)(hd + 0.5f) % 360);
  D2::line(cx, ty + 32 * sU, cx - 7 * sU, ty + 42 * sU, 2 * sU, HG); D2::line(cx, ty + 32 * sU, cx + 7 * sU, ty + 42 * sU, 2 * sU, HG);
  // data blocks
  float bx = cx - 400 * sU, by = cy - 40 * sU;
  D2::textf(gHud, bx, by, 26 * sU, HG, 2, "%.0f", spdVal(hsp));
  D2::text(gHud, gSet.metric ? "KM/H" : "KT", bx + 6 * sU, by + 6 * sU, 16 * sU, HG, 0);
  float ax = cx + 400 * sU;
  D2::textf(gHud, ax, by, 26 * sU, HG, 0, "%.0f", altVal(u.pos.y));
  D2::text(gHud, gSet.metric ? "M" : "FT", ax + 80 * sU, by + 6 * sU, 16 * sU, HG, 0);
  D2::textf(gHud, ax, by + 32 * sU, 22 * sU, HG, 0, "RA %.0f", altVal(u.agl));
  D2::textf(gHud, ax, by + 58 * sU, 22 * sU, u.vspeed < -6 && u.agl < 60 ? HR : HG, 0, "VS %+.1f m/s", u.vspeed);
  // collective bar
  float bh = 220 * sU, bxw = W - 90 * sU, byt = cy - bh * 0.5f;
  D2::rect(bxw, byt, 20 * sU, bh, 2 * sU, HG);
  D2::frect(bxw + 3 * sU, byt + bh - 3 * sU - (bh - 6 * sU) * u.coll, 14 * sU, (bh - 6 * sU) * u.coll, HGD);
  float hv = heliFor(u.type).hoverColl;
  D2::line(bxw - 6 * sU, byt + bh - (bh) * hv, bxw + 26 * sU, byt + bh - bh * hv, 2 * sU, HY);
  D2::text(gHud, "COLL", bxw + 10 * sU, byt + bh + 8 * sU, 18 * sU, HG, 1);
  float bx2 = 60 * sU, by2 = H - 170 * sU;
  D2::textf(gHud, bx2, by2, 20 * sU, HG, 0, "ROTOR %3d%%", (int)(u.rotorSpd * 100));
  D2::textf(gHud, bx2, by2 + 24 * sU, 20 * sU, HG, 0, "FUEL %d kg", (int)u.fuel);
  D2::textf(gHud, bx2, by2 + 48 * sU, 20 * sU, u.assist ? HG : HY, 0, "STAB %s", u.assist ? "ON" : "OFF");
  D2::textf(gHud, bx2, by2 + 72 * sU, 20 * sU, HG, 0, "%s", u.onGround ? "ON GROUND" : "AIRBORNE");
  if (G.autopilot) D2::text(gHud, "ALT/HDG HOLD", bx2, by2 + 96 * sU, 20 * sU, HG);
  bool blink = fmodf(time, 0.5f) < 0.3f;
  float wy = cy + 150 * sU;
  if (u.rotorSpd < 0.9f && u.coll > 0.2f && u.pos.y - 0 > 0 && !u.onGround && blink) { D2::text(gHud, "LOW ROTOR", cx, wy, 36 * sU, HR, 1); wy += 40 * sU; }
  if (!u.onGround && u.agl < 60.f && u.vspeed < -6.f && blink) { D2::text(gHud, "SINK RATE", cx, wy, 36 * sU, HR, 1); wy += 40 * sU; }
  if (u.fuel < 150.f && blink) { D2::text(gHud, "FUEL LOW", cx, wy, 28 * sU, HY, 1); wy += 34 * sU; }
  if (u.hp < u.maxHp * 0.35f && blink) D2::text(gHud, "DAMAGE", cx, wy, 28 * sU, HR, 1);
}

static void hudWeapons(Unit& u, int W, int H, float time) {
  float x, y;
  // gun sight (external views have no boresight of their own)
  if (G.view >= 2 && !G.scope && projectToScreen(u.pos + qfwd(u.q) * 600.f, x, y, W, H)) {
    D2::circle(x, y, 16 * sU, 2 * sU, HG, 24);
    D2::fcircle(x, y, 2.5f * sU, HG, 8);
  }
  if (G.scope) {
    float cx = W * 0.5f, cy = H * 0.5f, R = H * 0.42f;
    Unit* t = U(G.target); float d = t && t->alive ? dist(t->pos, u.pos) : 0;
    float ax = 0, ay = 0; bool on = false;
    if (t && t->alive) { V3 a = isAircraft(*t) ? gunAim(u, *t) : t->pos; on = d < (hasPowers(u.type) ? 3500.f : 1500.f) && dot(norm(a - u.pos), qfwd(u.q)) > cosf((isDrone(*t) || !hasPowers(u.type) ? 3.f : 1.4f) * DEG); (void)ax; (void)ay; }
    uint32_t c = on ? RGBA(255, 90, 70) : HG;
    D2::circle(cx, cy, R, 3 * sU, HGD, 72); D2::circle(cx, cy, 34 * sU, 2.5f * sU, c, 36); D2::fcircle(cx, cy, 3 * sU, c, 8);
    for (int k = 0; k < 4; k++) { float dx = k == 0 ? 1.f : (k == 1 ? -1.f : 0.f), dy = k == 2 ? 1.f : (k == 3 ? -1.f : 0.f); D2::line(cx + dx * 48 * sU, cy + dy * 48 * sU, cx + dx * R, cy + dy * R, 1.5f * sU, HGD); }
    if (d > 0) D2::textf(gHud, cx, cy + R * 0.80f, 24 * sU, c, 1, on ? "%.1f km  -  FIRE" : "%.1f km", d / 1000.f);
    D2::text(gHud, "SCOPE  (8 to close)", cx, cy + R * 0.80f + 30 * sU, 18 * sU, HGD, 1);
  }
  // target markers
  for (auto& t : G.units) {
    if (!t.alive || t.team != T_ENEMY) continue;
    float d = dist(t.pos, u.pos);
    if (d > 12000.f || !projectToScreen(t.pos, x, y, W, H)) continue;
    bool sel = t.id == G.target;
    float s = (sel ? 20.f : 8.f) * sU;
    if (sel) D2::rect(x - s, y - s, 2 * s, 2 * s, 2.5f * sU, G.locked && fmodf(time, 0.3f) < 0.15f ? HY : HR);
    else D2::rect(x - s, y - s, 2 * s, 2 * s, 1.5f * sU, RGBA(255, 70, 60, 170));
    if (sel) {
      D2::textf(gHud, x, y + s + 4 * sU, 18 * sU, HR, 1, "%s  %.1f km", t.ai == AI_NET ? t.name : gDefs[t.type].name, d / 1000.f);
      if (mpUnitSafe(t.id)) D2::text(gHud, "CANNOT BE HURT YET", x, y + s + 24 * sU, 15 * sU, RGBA(120, 185, 255), 1);
      // where to aim the cannon so the shots meet a moving target
      float ax, ay;
      if (!mpActive() && isAircraft(t) && d < 1600.f && !hasPowers(u.type) && u.ammo[W_GUN] > 0 && projectToScreen(gunAim(u, t), ax, ay, W, H)) {
        bool on = dot(norm(gunAim(u, t) - u.pos), qfwd(u.q)) > cosf(3.f * DEG);   // aim assist does the rest
        uint32_t c = on ? RGBA(255, 255, 255) : HY;
        D2::line(x, y, ax, ay, 1.5f * sU, RGBA(255, 210, 70, 110));
        D2::circle(ax, ay, 13 * sU, 3 * sU, c, 24); D2::fcircle(ax, ay, 3 * sU, c, 8);
        if (on) D2::text(gHud, "FIRE", ax, ay + 18 * sU, 20 * sU, c, 1);
      }
      if (G.locked) D2::text(gHud, "LOCK - press F", x, y - s - 24 * sU, 20 * sU, HY, 1);
    } else if (t.ai == AI_NET) D2::text(gHud, t.name, x, y + s + 3 * sU, 16 * sU, HR, 1);
  }
  // bomb impact marker
  if (G.weapon == W_BOMB && u.ammo[W_BOMB] > 0 && !u.onGround) {
    V3 hit;
    if (computeBombImpact(u, hit, nullptr) && projectToScreen(hit, x, y, W, H)) {
      D2::circle(x, y, 14 * sU, 2.5f * sU, HY, 20);
      D2::line(x - 24 * sU, y, x - 14 * sU, y, 2 * sU, HY); D2::line(x + 14 * sU, y, x + 24 * sU, y, 2 * sU, HY);
      D2::text(gHud, "BOMB", x, y + 18 * sU, 16 * sU, HY, 1);
    }
  }
  if (gDefs[u.type].ammo[W_GUN] == 0) return;   // unarmed
  // ammunition panel, right of centre at the bottom
  float px = W - 470 * sU, py = H - 150 * sU;
  if (hasPowers(u.type)) D2::text(gHud, "  LASER", px, py, 20 * sU, G.energy > 15.f || u.beamOn ? HG : HR);
  else D2::textf(gHud, px, py, 20 * sU, u.ammo[W_GUN] ? HG : HR, 0, "  CANNON  %d", u.ammo[W_GUN]);
  py += 26 * sU;
  const int order[3] = {W_SRAAM, W_ROCKET, W_BOMB};
  for (int w : order) {
    if (fullAmmo(u.type, w) == 0) continue;
    bool sel = w == G.weapon;
    D2::textf(gHud, px, py, 20 * sU, sel ? HY : HGD, 0, "%s %s  %d", sel ? ">" : " ", weaponName(w), u.ammo[w]);
    py += 26 * sU;
  }
}

// objective marker + messages + mission panel
static void hudMission(Unit& u, int W, int H, float time) {
  Mission& M = G.mission;
  // find active objective
  Objective* o = nullptr;
  for (auto& ob : M.obj) if (ob.status == 0) { o = &ob; break; }
  if (o && M.type != MT_FREE) {
    float x, y;
    V3 tp = o->pos; tp.y = std::max(tp.y, gWorld.groundAt(tp.x, tp.z)) + 30.f;
    float d = dist(u.pos, tp);
    bool drones = M.type == MT_DRONES || M.type == MT_CHASE;                     // they have red boxes when in view: only an arrow is needed
    if (projectToScreen(tp, x, y, W, H) && (!drones || (x > 0 && x < W && y > 0 && y < H))) {
      if (!drones) {
      x = clampf(x, 40 * sU, W - 40 * sU); y = clampf(y, 90 * sU, H - 60 * sU);
      D2::line(x, y - 14 * sU, x + 14 * sU, y, 2.5f * sU, HY); D2::line(x + 14 * sU, y, x, y + 14 * sU, 2.5f * sU, HY);
      D2::line(x, y + 14 * sU, x - 14 * sU, y, 2.5f * sU, HY); D2::line(x - 14 * sU, y, x, y - 14 * sU, 2.5f * sU, HY);
      char b[32]; if (gSet.metric) snprintf(b, sizeof b, "%.1f km", d / 1000.f); else snprintf(b, sizeof b, "%.1f nm", d / 1852.f);
      D2::text(gHud, b, x, y + 20 * sU, 18 * sU, HY, 1);
      }
    } else if (!drones || G.waveT < 0) {
      // off-screen arrow at screen edge
      V3 rel = qrot(qconj(gCam.q), tp - gCam.pos);
      float ang = atan2f(-rel.y, rel.x);
      float ex = W * 0.5f + cosf(ang) * H * 0.4f, ey = H * 0.5f + sinf(ang) * H * 0.4f;
      D2::tri(ex + cosf(ang) * 16 * sU, ey + sinf(ang) * 16 * sU, ex + cosf(ang + 2.5f) * 14 * sU, ey + sinf(ang + 2.5f) * 14 * sU, ex + cosf(ang - 2.5f) * 14 * sU, ey + sinf(ang - 2.5f) * 14 * sU, HY);
    }
  }
  if (M.type == MT_FREE && !mpActive()) {                   // the nearest crystal, once the scanner picks it up
    V3 q; float x, y, d; const uint32_t c = RGBA(255, 205, 80);
    if (crystalsLeft(u.pos, q) && (d = dist(q, u.pos)) < scanRange() && projectToScreen(q, x, y, W, H) && x > 0 && x < W && y > 0 && y < H) {
      float s = 11 * sU; D2::line(x, y - s, x + s * 0.6f, y, 2 * sU, c); D2::line(x + s * 0.6f, y, x, y + s, 2 * sU, c); D2::line(x, y + s, x - s * 0.6f, y, 2 * sU, c); D2::line(x - s * 0.6f, y, x, y - s, 2 * sU, c);
      if (gSet.metric) D2::textf(gHud, x, y + 15 * sU, 16 * sU, c, 1, "CRYSTAL %.1f km", d / 1000.f); else D2::textf(gHud, x, y + 15 * sU, 16 * sU, c, 1, "CRYSTAL %.1f nm", d / 1852.f);
    }
  }
  // objective panel top-left
  float x = 30 * sU, y = 28 * sU;
  if (M.type != MT_FREE) {
    D2::text(gUi, M.title.c_str(), x, y, 22 * sU, RGBA(255, 255, 255, 230)); y += 28 * sU;
    if (M.timeLimit > 0) {
      float left = std::max(0.f, M.timeLimit - M.elapsed);
      D2::textf(gUi, x, y, 20 * sU, left < 60 ? HR : RGBA(255, 255, 255, 220), 0, "TIME %d:%02d", (int)left / 60, (int)left % 60); y += 26 * sU;
    }
    for (auto& ob : M.obj) {
      if (ob.hidden && ob.status == 0 && &ob != o) continue;
      if (ob.status == 0 && &ob != o) continue;
      uint32_t c = ob.status == 1 ? RGBA(120, 255, 120) : (ob.status == 2 ? HR : RGBA(255, 230, 120));
      std::string t = (ob.status == 1 ? "[x] " : "[ ] ") + ob.text;
      float wmax = 520 * sU;
      D2::rect(0, 0, 0, 0, 0, 0);
      drawWrapped(t, x, y, wmax, 18 * sU, c);
      y += wrappedHeight(t, wmax, 18 * sU);
      if (ob.status == 0 && ob.timer > 0 && (ob.type == 1 || ob.type == 3 || ob.type == 7)) {
        float f = sat(ob.progress / ob.timer);
        D2::rect(x, y, 200 * sU, 10 * sU, 1.5f * sU, c); D2::frect(x + 2 * sU, y + 2 * sU, (200 * sU - 4 * sU) * f, 6 * sU, c); y += 18 * sU;
      }
    }
  } else {
    D2::text(gUi, mpActive() ? "BATTLE" : "FREE ROAM", x, y, 20 * sU, RGBA(255, 255, 255, 200));
    if (!mpActive() && !gCrystals.empty()) {
      V3 q; int left = crystalsLeft(u.pos, q), pl = 0; for (auto& p : gPlaces) pl += p.got;
      D2::textf(gUi, x, y + 28 * sU, 18 * sU, RGBA(255, 215, 110), 0, "CRYSTALS %d/%d    PLACES %d/%d    CREDITS %d", (int)gCrystals.size() - left, (int)gCrystals.size(), pl, (int)gPlaces.size(), gProg.credits);
    }
  }
  // messages bottom center
  float my = H - (hasPowers(u.type) ? 172 : 150) * sU;
  for (int i = (int)G.msgs.size() - 1; i >= 0; i--) {
    auto& m = G.msgs[i];
    float a = sat(m.t / 1.f);
    D2::text(gUi, m.text.c_str(), W * 0.5f, my, 24 * sU, withA(m.col, a), 1);
    my -= 30 * sU;
  }
  (void)time;
}

// centred HUD text on a dark plate, readable over snow and sand
static void plateText(const char* t, float x, float y, float size, uint32_t col) {
  float w = gHud.width(t, size) + 16 * sU;
  D2::frect(x - w * 0.5f, y - 2 * sU, w, size * 1.25f, RGBA(0, 15, 10, 150));
  D2::text(gHud, t, x, y, size, col, 1);
}

// Airport direction, and glide path guidance once lined up with a runway
static void hudAirport(Unit& u, int W, int H) {
  const uint32_t C = RGBA(120, 200, 255), CD = RGBA(120, 200, 255, 130);
  int sel = navBase();
  if (sel < 0) return;
  auto distText = [](char* b, size_t n, float m) { if (gSet.metric) snprintf(b, n, "%.1f km", m / 1000.f); else snprintf(b, n, "%.1f nm", m / 1852.f); };
  float x, y; char b[96], dt[24];
  // world markers over each airport
  for (int i = 0; i < (int)G.bases.size(); i++) {
    Base& bs = G.bases[i];
    float d = dist2d(bs.pos, u.pos);
    if (d < 1500.f || (d > 60000.f && i != sel)) continue;
    V3 tp = bs.pos + V3(0, 60.f, 0);
    uint32_t c = i == sel ? C : CD;
    if (d < 150000.f && projectToScreen(tp, x, y, W, H) && x > 0 && x < W && y > 0 && y < H) {
      D2::tri(x, y, x - 8 * sU, y - 14 * sU, x + 8 * sU, y - 14 * sU, c);
      distText(dt, sizeof dt, d);
      snprintf(b, sizeof b, "%s %s", bs.name.c_str(), dt);
      plateText(b, x, y - 40 * sU, 17 * sU, c);
    } else if (i == sel) {
      V3 rel = qrot(qconj(gCam.q), tp - gCam.pos);
      float ang = atan2f(-rel.y, rel.x), R = H * 0.36f;
      float ex = W * 0.5f + cosf(ang) * R, ey = H * 0.5f + sinf(ang) * R;
      D2::tri(ex + cosf(ang) * 18 * sU, ey + sinf(ang) * 18 * sU, ex + cosf(ang + 2.5f) * 15 * sU, ey + sinf(ang + 2.5f) * 15 * sU, ex + cosf(ang - 2.5f) * 15 * sU, ey + sinf(ang - 2.5f) * 15 * sU, C);
    }
  }
  if (u.onGround) return;
  Base& bs = G.bases[sel];
  float cx = W * 0.5f;
  V3 f = qfwd(u.q);
  float hdg = atan2f(f.x, -f.z);
  Approach a = runwayApproach(u, bs);
  if (mpActive() && !u.wantGear) a.active = false;   // fighting over the runway, not landing
  // steering line under the heading tape
  float brg = atan2f(bs.pos.x - u.pos.x, -(bs.pos.z - u.pos.z));
  float turn = wrapPi(brg - hdg) / DEG;
  distText(dt, sizeof dt, dist2d(bs.pos, u.pos));
  if (!a.active) {
    if (fabsf(turn) < 4.f) snprintf(b, sizeof b, "%s  %s  STRAIGHT AHEAD", bs.name.c_str(), dt);
    else snprintf(b, sizeof b, "%s  %s  TURN %s %d", bs.name.c_str(), dt, turn > 0 ? "RIGHT" : "LEFT", (int)(fabsf(turn) + 0.5f));
    plateText(b, cx, 112 * sU, 20 * sU, C);
  }
  if (G.view <= 1 && u.kind == K_JET && fabsf(turn) < 48.f) {   // bearing bug on the heading tape
    float bx = cx + turn * 5.2f * sU;
    D2::tri(bx, 62 * sU, bx - 8 * sU, 76 * sU, bx + 8 * sU, 76 * sU, C);
  }
  if (!a.active) return;
  // glide path gates leading to the runway
  V3 right(-a.dir.z, 0, a.dir.x);
  for (float t = 500.f; t < std::min(a.dist - 150.f, 5000.f); t += 500.f) {
    V3 c = a.aim - a.dir * t + V3(0, t * tanf(kGlide) + 2.f, 0);
    float px[4], py[4]; bool ok = true;
    const float hx[4] = {-30, 30, 30, -30}, hy[4] = {-15, -15, 15, 15};
    for (int k = 0; k < 4 && ok; k++) ok = projectToScreen(c + right * hx[k] + V3(0, hy[k], 0), px[k], py[k], W, H);
    if (ok) for (int k = 0; k < 4; k++) D2::line(px[k], py[k], px[(k + 1) & 3], py[(k + 1) & 3], 2 * sU, CD);
  }
  // deviation box: fly toward the bars
  float gx = 160 * sU, gy = H - 350 * sU, r = 75 * sU;
  D2::frect(gx - r, gy - r, 2 * r, 2 * r, RGBA(0, 15, 10, 170));
  D2::rect(gx - r, gy - r, 2 * r, 2 * r, 2 * sU, CD);
  D2::circle(gx, gy, 6 * sU, 2 * sU, HG, 16);
  float lx = clampf(-a.loc / (5.f * DEG), -.95f, .95f), ly = clampf(a.gs / (1.5f * DEG), -.95f, .95f);
  bool locOk = fabsf(a.loc) < 1.f * DEG, gsOk = fabsf(a.gs) < 0.5f * DEG;
  D2::line(gx + lx * r, gy - r, gx + lx * r, gy + r, 3 * sU, locOk ? HG : HY);
  D2::line(gx - r, gy + ly * r, gx + r, gy + ly * r, 3 * sU, gsOk ? HG : HY);
  float rh = trueHdg(atan2f(a.dir.x, -a.dir.z));
  distText(dt, sizeof dt, std::max(a.dist, 0.f));
  snprintf(b, sizeof b, "RUNWAY %03d  %s", (int)(rh + 0.5f) % 360, dt);
  plateText(b, gx, gy - r - 30 * sU, 18 * sU, C);
  // plain-language call
  float want = approachSpeed(u.type);
  const char* v = gsOk ? "ON GLIDE PATH" : (a.gs > 0 ? "TOO HIGH" : "TOO LOW");
  const char* h = locOk ? "LINED UP" : (a.loc > 0 ? "RUNWAY IS LEFT" : "RUNWAY IS RIGHT");
  const char* s = u.speed > want + 12.f ? "SLOW DOWN" : (u.speed < want - 8.f ? "ADD POWER" : "SPEED GOOD");
  snprintf(b, sizeof b, "%s  -  %s  -  %s", h, v, s);
  plateText(b, cx, 112 * sU, 20 * sU, locOk && gsOk ? HG : HY);
  if (a.terrain) plateText("HILLS ON APPROACH - STAY HIGH", cx, 142 * sU, 20 * sU, HR);
}

static void hudThrusters(Unit& u, int W, int H) {
  if (!u.wantLift && u.liftPos < 0.05f) return;
  float cx = W * 0.5f, y = H * 0.5f + 190 * sU;
  float ht = std::max(0.f, u.agl + (gModels[u.type].gearPts.empty() ? 0.f : gModels[u.type].gearPts[0].y));
  // steepest ground right below
  float deg = acosf(clampf(gWorld.normalAt(u.pos.x, u.pos.z).y, 0.f, 1.f)) / DEG;
  bool water = gWorld.heightAt(u.pos.x, u.pos.z) < 0.5f;
  char b[112];
  snprintf(b, sizeof b, "THRUSTERS   HEIGHT %.0f %s   %s %.1f m/s   SPEED %.0f", altVal(ht), gSet.metric ? "m" : "ft", u.vspeed > 0 ? "UP" : "DOWN", fabsf(u.vspeed), spdVal(u.speed));
  plateText(b, cx, y, 22 * sU, HG);
  if (!u.onGround) plateText(water ? "WATER BELOW" : deg > 12.f ? "GROUND BELOW: TOO STEEP" : "GROUND BELOW: GOOD", cx, y + 32 * sU, 20 * sU, water || deg > 12.f ? HR : HG);
  plateText("S up   W down faster   A/D sideways   Q/E turn   Shift/Ctrl forward speed", cx, y + 62 * sU, 17 * sU, RGBA(230, 235, 230));
}

static void hudNav(Unit& u, int W, int H) {
  // mini compass-radar bottom right: bases and objective
  float r = 90 * sU, cx = W - 130 * sU, cy = H - 130 * sU;
  D2::fcircle(cx, cy, r, RGBA(0, 20, 0, 110), 40);
  D2::circle(cx, cy, r, 2 * sU, HGD, 40);
  D2::circle(cx, cy, r * 0.5f, 1 * sU, HGD, 30);
  V3 f = qfwd(u.q);
  float hdg = atan2f(f.x, -f.z);
  // down in a canyon the radar zooms in and shows the bends ahead
  static float range = 12000.f;
  range += ((gWorld.inGorge(u.pos.x, u.pos.z, 0) && u.agl < 500.f ? 3000.f : 12000.f) - range) * 0.04f;
  for (auto& c : gWorld.canyons) {
    float px = 0, py = 0; bool on = false;
    for (float s = 0; s <= c.length(); s += 120.f) {
      V3 p = c.at(s); float dx = p.x - u.pos.x, dz = p.z - u.pos.z, rr = sqrtf(dx * dx + dz * dz), a = atan2f(dx, -dz) - hdg;
      float x = cx + sinf(a) * rr / range * r, y = cy - cosf(a) * rr / range * r; bool in = rr < range * 0.96f;
      bool cave = false; for (auto& v : gWorld.caves) if (&gWorld.canyons[v.canyon] == &c && !v.arch && s > v.s0 && s < v.s1 + 120.f) cave = true;
      if (in && on) D2::line(px, py, x, y, std::max(2.f * sU, std::min(c.w * 2.f / range * r, 12.f * sU)), cave ? RGBA(210, 110, 255, 210) : RGBA(255, 190, 90, 130));
      px = x; py = y; on = in;
    }
  }
  auto blip = [&](V3 p, uint32_t c, float s, bool sq) {
    float dx = p.x - u.pos.x, dz = p.z - u.pos.z;
    float rr = sqrtf(dx * dx + dz * dz);
    float a = atan2f(dx, -dz) - hdg;
    float k = std::min(rr / range, 1.f) * r;
    float x = cx + sinf(a) * k, y = cy - cosf(a) * k;
    if (sq) D2::frect(x - s, y - s, 2 * s, 2 * s, c); else D2::fcircle(x, y, s, c, 10);
  };
  for (auto& k : gCrystals) if (!k.got && dist2d(k.pos, u.pos) < scanRange()) blip(k.pos, RGBA(255, 205, 80), 3.5f * sU, false);
  for (auto& b : G.bases) {
    blip(b.pos, RGBA(120, 200, 255), 4 * sU, true);
    float dx = b.pos.x - u.pos.x, dz = b.pos.z - u.pos.z, rr = sqrtf(dx * dx + dz * dz);
    if (!b.hasRunway || rr > range * 0.85f) continue;   // runway orientation
    float a = atan2f(dx, -dz) - hdg, ra = atan2f(sinf(b.yaw), -cosf(b.yaw)) - hdg;
    float x = cx + sinf(a) * rr / range * r, y = cy - cosf(a) * rr / range * r, l = 13 * sU;
    D2::line(x - sinf(ra) * l, y + cosf(ra) * l, x + sinf(ra) * l, y - cosf(ra) * l, 2 * sU, RGBA(120, 200, 255));
  }
  for (auto& ob : G.mission.obj) if (ob.status == 0 && !ob.hidden) { blip(ob.pos, HY, 5 * sU, false); break; }
  for (auto& o : G.units) if (o.alive && o.kind == K_TRANSPORT && o.id != u.id) blip(o.pos, RGBA(120, 255, 120), 3 * sU, false);
  for (auto& o : G.units) if (o.alive && o.team == T_ENEMY) blip(o.pos, HR, 3 * sU, false);
  for (auto& o : G.units) if (o.alive && o.ai == AI_NET && o.team != T_ENEMY) blip(o.pos, RGBA(120, 185, 255), 3 * sU, false);
  D2::tri(cx, cy - 8 * sU, cx - 5 * sU, cy + 6 * sU, cx + 5 * sU, cy + 6 * sU, HG);
}

// X-77: the energy store and what is drawing on it
static void hudEnergy(const Unit& u, int W, int H, float time) {
  if (!hasPowers(u.type)) return;
  float w = 420 * sU, h = 16 * sU, x = W * 0.5f - w * 0.5f, y = H - 118 * sU, f = G.energy / 100.f;
  bool low = f < 0.2f;
  uint32_t c = low ? (fmodf(time, 0.4f) < 0.25f ? HR : HY) : HG;
  D2::frect(x - 4 * sU, y - 4 * sU, w + 8 * sU, h + 8 * sU, RGBA(0, 15, 25, 150));
  D2::rect(x, y, w, h, 1.5f * sU, HGD);
  D2::frect(x + 3 * sU, y + 3 * sU, (w - 6 * sU) * f, h - 6 * sU, c);
  for (int i = 1; i < 10; i++) D2::frect(x + w * i / 10.f - sU, y + 2 * sU, 2 * sU, h - 4 * sU, RGBA(0, 15, 25, 220));
  D2::text(gHud, "ENERGY", x - 14 * sU, y - 3 * sU, 20 * sU, c, 2);
  const uint32_t on = RGBA(255, 255, 255);
  D2::text(gHud, "N BOOST", x + w + 16 * sU, y - 15 * sU, 18 * sU, u.boosting ? on : HGD);
  D2::text(gHud, G.shieldWait > 0 ? "SHIELD RESTARTING" : (u.shieldOn ? "I SHIELD UP" : "I SHIELD"), x + w + 16 * sU, y + 8 * sU, 18 * sU, G.shieldWait > 0 ? HR : (u.shieldOn ? on : HGD));
}

// Drone attack: health, flares and missile warning
static void hudDrones(const Unit& u, int W, int H) {
  if (!dronesOut()) return;
  float x = 30 * sU, y = H * 0.5f - 60 * sU, f = sat(u.hp / u.maxHp);
  uint32_t c = f < 0.35f ? HR : (f < 0.7f ? HY : HG);
  D2::textf(gHud, x, y, 20 * sU, c, 0, "HEALTH %d%%", (int)ceilf(f * 100));
  D2::rect(x, y + 27 * sU, 200 * sU, 12 * sU, 1.5f * sU, c); D2::frect(x + 2 * sU, y + 29 * sU, 196 * sU * f, 8 * sU, c);
  D2::textf(gHud, x, y + 48 * sU, 20 * sU, G.flares ? HG : HR, 0, "FLARES %d (U)", G.flares);
  if (G.waveT < 0 && !u.onGround) D2::text(gHud, G.chaseOff ? "CAVE AHEAD: TAB OFF, STEER YOURSELF" : G.chasing ? "TURNING TO TARGET" : "HOLD TAB: TURN TO TARGET", x, y + 74 * sU, 20 * sU, G.chaseOff ? HR : G.chasing ? RGBA(255, 255, 255) : HY);
  if (!G.scope) D2::text(gHud, "8: SCOPE", x, y + 100 * sU, 20 * sU, HGD);
  drawMissileWarning(W, H, G.flares);
}

void drawHUD(int W, int H, float time) {
  sU = H / 1080.f;
  Unit* u = playerUnit();
  bool nova = u && hasPowers(u->type);
  HG = nova ? RGBA(90, 225, 255) : RGBA(90, 255, 120); HGD = nova ? RGBA(90, 225, 255, 175) : RGBA(90, 255, 120, 110);
  D2::begin(W, H);
  if (u && G.hudOn) {
    if (G.scope) {}
    else if (G.view <= 1) { if (u->kind == K_HELI) hudHeli(*u, W, H, time); else hudPlane(*u, W, H, time); }
    else {
      V3 f = qfwd(u->q); float hd = trueHdg(atan2f(f.x, -f.z));
      float sp = u->kind == K_HELI ? sqrtf(u->vel.x * u->vel.x + u->vel.z * u->vel.z) : u->speed;
      D2::textf(gHud, W * 0.5f, H - 70 * sU, 24 * sU, HG, 1, "HDG %03d    SPD %.0f    ALT %.0f    AGL %.0f", (int)(hd + 0.5f) % 360, spdVal(sp), altVal(u->pos.y), altVal(u->agl));
      D2::textf(gHud, W * 0.5f, H - 40 * sU, 18 * sU, HGD, 1, "%s  -  keys 1-7 / V change view", gViewNames[G.view]);
    }
    hudAirport(*u, W, H);
    hudThrusters(*u, W, H);
    hudNav(*u, W, H);
    hudWeapons(*u, W, H, time);
    hudEnergy(*u, W, H, time);
    hudDrones(*u, W, H);
  }
  if (u && G.hudOn && !u->onGround) {                     // air brake and sharp turn
    char b[80]; const char* un = gSet.metric ? "KM/H" : "KT";
    if (u->sharpOn) { snprintf(b, sizeof b, u->sharp < 0 ? "<<  SHARP TURN  %.0f %s" : u->sharp > 0 ? "SHARP TURN  %.0f %s  >>" : "SHARP TURN: STEER LEFT OR RIGHT", spdVal(u->speed), un); plateText(b, W * 0.5f, H * 0.17f, 24 * sU, HY); }
    else if (u->brakePos > 0.2f) { snprintf(b, sizeof b, "AIR BRAKE  %.0f %s", spdVal(u->speed), un); plateText(b, W * 0.5f, H * 0.17f, 24 * sU, HY); }
    else if (!mpActive() && u->agl < 300.f && gWorld.inGorge(u->pos.x, u->pos.z, 0)) plateText("B: AIR BRAKE     KEY ABOVE TAB + A / D: SHARP TURN", W * 0.5f, H * 0.17f, 18 * sU, HG);
  }
  if (u) hudMission(*u, W, H, time);
  if (u && playerTipped()) {
    bool base = G.mission.type == MT_FREE;
    float cx = W * 0.5f, y = H * 0.5f + 90 * sU;
    D2::frect(cx - 420 * sU, y - 14 * sU, 840 * sU, (base ? 142 : 104) * sU, RGBA(0, 0, 0, 170));
    D2::text(gUi, "AIRCRAFT TIPPED OVER", cx, y, 34 * sU, HY, 1);
    D2::text(gUi, "BACKSPACE - flip it upright here", cx, y + 48 * sU, 26 * sU, RGBA(255, 255, 255), 1);
    if (base) D2::text(gUi, "ENTER - respawn at base", cx, y + 84 * sU, 26 * sU, RGBA(255, 255, 255), 1);
  }
  else if (G.respawn && !mpActive()) {
    D2::text(gUi, "AIRCRAFT LOST", W * 0.5f, H * 0.4f, 56 * sU, HR, 1);
    if (G.mission.type == MT_FREE) D2::text(gUi, "Press ENTER to respawn at base", W * 0.5f, H * 0.4f + 70 * sU, 26 * sU, RGBA(255, 255, 255), 1);
  }
  if (G.paused) {
    D2::frect(0, 0, (float)W, (float)H, RGBA(0, 0, 0, 120));
  }
  D2::flush();
}

// ------------------------------------------------------------------ map
static std::vector<uint32_t> sMap;
static const int MN = 192;
void buildMapTexture() {
  sMap.assign(MN * MN, 0);
  float S = World::SIZE;
  for (int j = 0; j < MN; j++) for (int i = 0; i < MN; i++) {
    float x = ((i + 0.5f) / MN - 0.5f) * S, z = ((j + 0.5f) / MN - 0.5f) * S;
    float h = gWorld.heightAt(x, z);
    float hx = gWorld.heightAt(x + 400, z) - gWorld.heightAt(x - 400, z);
    float sh = clampf(0.9f + hx * 0.0006f, 0.5f, 1.3f);
    V3 c;
    if (h < 0) { float d = sat(-h / 80.f); c = V3(0.10f, 0.28f, 0.45f) * (1.f - 0.5f * d) + V3(0.1f, 0.2f, 0.2f) * (1 - d) * 0.3f; }
    else if (gWorld.theme == TH_DESERT) c = V3(0.72f, 0.6f, 0.4f) * (0.8f + h * 0.0002f);
    else if (gWorld.theme == TH_ARCTIC) c = V3(0.85f, 0.9f, 0.95f) * (0.8f + h * 0.0002f);
    else { float t = sat(h / 1500.f); c = V3(0.25f, 0.42f, 0.2f) * (1 - t) + V3(0.5f, 0.45f, 0.38f) * t; }
    if (h >= 0) c = c * sh;
    sMap[j * MN + i] = RGBA((int)(sat(c.x) * 255), (int)(sat(c.y) * 255), (int)(sat(c.z) * 255), 255);
  }
}

void drawMap(int W, int H) {
  sU = H / 1080.f;
  D2::begin(W, H);
  D2::frect(0, 0, (float)W, (float)H, RGBA(5, 10, 8, 235));
  float ms = H * 0.86f, mx = (W - ms) * 0.5f, my = (H - ms) * 0.5f;
  if (sMap.empty()) buildMapTexture();
  float cell = ms / MN;
  for (int j = 0; j < MN; j++) for (int i = 0; i < MN; i++) D2::frect(mx + i * cell, my + j * cell, cell + 0.6f, cell + 0.6f, sMap[j * MN + i]);
  D2::rect(mx, my, ms, ms, 2, HG);
  auto toMap = [&](V3 p, float& x, float& y) { x = mx + (p.x / World::SIZE + 0.5f) * ms; y = my + (p.z / World::SIZE + 0.5f) * ms; };
  float x, y;
  for (auto& c : gWorld.canyons) {
    float px = 0, py = 0;
    for (float s = 0; s <= c.length(); s += 120.f) {
      toMap(c.at(s), x, y);
      bool cave = false; for (auto& v : gWorld.caves) if (&gWorld.canyons[v.canyon] == &c && !v.arch && s > v.s0 && s < v.s1 + 120.f) cave = true;
      if (s > 0) D2::line(px, py, x, y, (c.wall > 0 ? 9.f : cave ? 7.f : 4.f) * sU, c.wall > 0 ? RGBA(120, 190, 110, 150) : cave ? RGBA(200, 90, 255) : RGBA(255, 170, 60));
      px = x; py = y;
    }
    toMap(c.at(0), x, y); D2::circle(x, y, 7 * sU, 2 * sU, RGBA(255, 255, 255), 14);
    D2::text(gUi, c.name, x + 11 * sU, y - 9 * sU, 16 * sU, RGBA(255, 215, 150));
  }
  for (auto& b : G.bases) {
    toMap(b.pos, x, y);
    D2::frect(x - 6 * sU, y - 6 * sU, 12 * sU, 12 * sU, RGBA(120, 200, 255));
    D2::text(gUi, b.name.c_str(), x + 10 * sU, y - 10 * sU, 16 * sU, RGBA(255, 255, 255));
  }
  for (auto& p : gPlaces) {                                 // found places by name, the rest as question marks
    if (p.kind == 0 && !p.got) continue;
    toMap(p.pos, x, y);
    if (p.kind == 0) { D2::text(gUi, "FOUND", x + 11 * sU, y + 7 * sU, 13 * sU, RGBA(120, 255, 140)); continue; }
    if (p.got) { D2::fcircle(x, y, 4 * sU, RGBA(120, 255, 140), 10); D2::text(gUi, p.name.c_str(), x + 7 * sU, y - 16 * sU, 13 * sU, RGBA(120, 255, 140)); }
    else { D2::fcircle(x, y - 12 * sU, 10 * sU, RGBA(0, 20, 15, 210), 14); D2::text(gUi, "?", x, y - 21 * sU, 17 * sU, RGBA(255, 255, 255), 1); }
  }
  for (auto& k : gCrystals) if (!k.got && playerUnit() && dist2d(k.pos, playerUnit()->pos) < scanRange()) { toMap(k.pos, x, y); D2::fcircle(x, y, 4 * sU, RGBA(255, 205, 80), 6); }
  for (auto& ob : G.mission.obj) {
    if (ob.hidden && ob.status == 0) continue;
    toMap(ob.pos, x, y);
    uint32_t c = ob.status == 1 ? RGBA(120, 255, 120) : HY;
    D2::circle(x, y, 9 * sU, 2.5f * sU, c, 16);
    D2::fcircle(x, y, 3 * sU, c, 8);
  }
  for (auto& u : G.units) if (u.alive && u.team == T_ENEMY) { toMap(u.pos, x, y); D2::fcircle(x, y, 4 * sU, HR, 10); }
  for (auto& u : G.units) if (u.alive && u.ai == AI_NET && u.team != T_ENEMY) { toMap(u.pos, x, y); D2::fcircle(x, y, 4 * sU, RGBA(120, 185, 255), 10); }
  for (auto& u : G.units) if (u.alive && u.kind == K_TRANSPORT) { toMap(u.pos, x, y); D2::fcircle(x, y, 4 * sU, RGBA(120, 255, 120), 10); }
  if (Unit* p = playerUnit()) {
    toMap(p->pos, x, y);
    V3 f = qfwd(p->q); float a = atan2f(f.x, f.z);   // map: +x right, +z down
    float s = 12 * sU;
    D2::tri(x + sinf(a) * s, y + cosf(a) * s, x + sinf(a + 2.5f) * s, y + cosf(a + 2.5f) * s, x + sinf(a - 2.5f) * s, y + cosf(a - 2.5f) * s, RGBA(255, 80, 80));
  }
  D2::text(gUi, "MAP  -  press M to close      orange: canyon   purple: cave   white ring: way in", W * 0.5f, my - 30 * sU, 22 * sU, RGBA(255, 255, 255), 1);
  D2::flush();
}
