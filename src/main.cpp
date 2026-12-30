// Flight simulator: main loop, menus, state machine
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>
#include "gfx.h"
#include "world.h"
#include "post.h"
#include "models.h"
#include "sim.h"
#include "render.h"
#include "ui.h"
#include "audio.h"
#include "mpui.h"
#include "platform.h"
#include "progress.h"

enum State { ST_MENU, ST_BRIEF, ST_FLY, ST_DEBRIEF, ST_LOBBY, ST_HANGAR };
static State sState = ST_MENU;
static int W = 1920, H = 1080;
static SDL_Window* sWin = nullptr;
static bool sRun = true, sMapOn = false, sPauseMenu = false;
static int sPauseSel = 0;

// menu options
static int mMode = 0, mMType = 0, mCraft = 0, mTheme = 3, mTod = 1, mWx = 1, mSel = 0;
static const int craftIds[] = {M_F16, M_F22, M_A10, M_AH64, M_UH60, M_NOVA};
static const int NCRAFT = sizeof craftIds / sizeof craftIds[0];
static const char* craftNames[NCRAFT] = {"F-16C Viper", "F-22 Raptor", "A-10C Warthog", "AH-64 Apache", "UH-60 Black Hawk", "X-77 Nova"};
static const int NMT = 12;
static const char* mtNames[NMT] = {"Random", "Canyon run", "Approach & landing", "Formation escort", "Aerial survey", "Search & rescue (heli)", "Cargo delivery (heli)", "Target practice", "Canyon chase (jets)", "Drone nest", "Crystal hunt", "Canyon rescue (heli)"};
static const int mtIds[NMT] = {0, MT_INTERCEPT, MT_STRIKE, MT_ESCORT, MT_RECON, MT_RESCUE, MT_INSERT, MT_CAS, MT_CHASE, MT_NEST, MT_HUNT, MT_CANRESCUE};
enum { MD_ISLAND, MD_MISSION, MD_DRONES, MD_BATTLE, MD_COUNT };
static bool briefed() { return mMode == MD_MISSION || mMode == MD_DRONES; }   // modes that start with a briefing
static const char* modeNames[MD_COUNT] = {"Island free roam", "Missions", "Drone attack", "Multiplayer battle"};
static const char* themeNames[4] = {"Temperate", "Desert", "Arctic", "Random"};
static const char* todNames[4] = {"Morning", "Midday", "Dusk", "Night"};
static const char* wxNames[4] = {"Clear", "Scattered clouds", "Overcast", "Haze"};
static const char* qNames[4] = {"Low", "Medium", "High", "Ultra"};
enum { R_MODE, R_MTYPE, R_CRAFT, R_THEME, R_TOD, R_WX, R_GFX, R_SCALE, R_DYN, R_ASSIST, R_MOUSE, R_INVERT, R_UNITS, R_VOL, R_HANGAR, R_START, R_QUIT, R_COUNT };

static float sCurScale = 0.85f;
static float sTime = 0, sFrameAvg = 16.6f, sGpuAvg = 8.f;
static GLuint sQ[2] = {0, 0}; static int sQi = 0; static bool sQValid[2] = {false, false};
static bool sKeysPrev[512];
static uint32_t sSeedCounter = 1;
static int sWinW, sWinH;
static std::string sDebriefText;
static const char* sShot = nullptr; static int sShotFrame = 0;

static void screenshot(const char* path, int w, int h) {
  std::vector<uint8_t> px(w * h * 3), flip(w * h * 3);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
  for (int y = 0; y < h; y++) memcpy(&flip[y * w * 3], &px[(h - 1 - y) * w * 3], w * 3);
  stbi_write_png(path, w, h, 3, flip.data(), w * 3);
}

static void applyScale(float s) {
  s = clampf(s, 0.5f, 1.f);
  sCurScale = s;
  gPost.resize(W, H, s);
}

static void drawFrameWorld(bool menuOrbit) {
  PostParams pp;
  pp.night = gWorld.atmo.night; pp.time = sTime;
  pp.bloomOn = gSet.bloom;
  Unit* p = playerUnit();
  if (p) pp.gBlack = p->gTunnel;
  pp.hurt = G.hurt; pp.flash = G.flash;
  renderScene(sTime, W, H);
  gPost.endScene(pp);
  (void)menuOrbit;
}

static void loadingScreen(const char* msg) {
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, W, H);
  glClearColor(0.02f, 0.03f, 0.04f, 1); glClear(GL_COLOR_BUFFER_BIT);
  D2::begin(W, H);
  float u = H / 1080.f;
  D2::text(gUi, msg, W * 0.5f, H * 0.45f, 40 * u, RGBA(220, 230, 220), 1);
  D2::text(gUi, "Building terrain...", W * 0.5f, H * 0.45f + 60 * u, 22 * u, RGBA(140, 160, 140), 1);
  D2::flush();
  SDL_GL_SwapWindow(sWin);
}

static int mIsle = 0;                                      // free roam: 0 a new island, 1 the last one again
static bool oldIsle() { return mMode == MD_ISLAND && mIsle == 1 && gProg.isle; }
static void rebuildWorld(bool mission, bool fly = false) {
  mission = mission && briefed();
  loadingScreen(mission ? "GENERATING MISSION" : "GENERATING WORLD");
  uint32_t seed = (uint32_t)SDL_GetTicks() * 2654435761u + (sSeedCounter++) * 977u;
  seed = seed % 100000 + 1;
  int theme = mTheme == 3 ? (int)(hash32(seed) % 3) : mTheme;
  if (fly && oldIsle()) { seed = gProg.isle; theme = gProg.isleTheme; }
  int craft = craftIds[mCraft];
  if (fly && !mission && !mpActive()) rememberIsland(seed, theme);
  if (mission) {
    int t = mMode == MD_DRONES ? (int)MT_DRONES : mtIds[mMType];
    if (t == 0) {
      bool heli = gDefs[craft].kind == K_HELI;
      int jetT[8] = {MT_INTERCEPT, MT_STRIKE, MT_ESCORT, MT_RECON, MT_CAS, MT_CHASE, MT_NEST, MT_HUNT}, heT[7] = {MT_RESCUE, MT_INSERT, MT_RECON, MT_CAS, MT_NEST, MT_HUNT, MT_CANRESCUE};
      t = heli ? heT[hash32(seed + 3) % 7] : jetT[hash32(seed + 3) % 8];
    }
    generateMission(t, seed, craft, mTod, mWx, theme);
  } else startFreeRoam(seed, craft, mTod, mWx, theme, false);
  buildMapTexture();
  gLookYaw = gLookPitch = 0;
}

static void startFlight() {
  sState = ST_FLY;
  sMapOn = false; sPauseMenu = false; G.paused = false;
  G.view = gModels[G.craft].hasCockpit ? 0 : 1;
  SDL_SetRelativeMouseMode(SDL_TRUE);
  Unit* p = playerUnit();
  if (p) { p->assist = gSet.assist; p->wantGear = p->kind != K_HELI; }
  if (p && p->kind == K_JET) { p->cThrottle = 0.f; p->wantGear = true; p->gearPos = 1; }
}

static void toMenu() {
  mpLeave();
  sState = ST_MENU;
  SDL_SetRelativeMouseMode(SDL_FALSE);
  sMapOn = false; sPauseMenu = false; G.paused = false;
  rebuildWorld(false);   // fresh backdrop with chosen craft
}

// ------------------------------------------------------------------ menus
static void menuLine(float x, float& y, const char* label, const char* val, bool sel, bool enabled, float u) {
  uint32_t c = !enabled ? RGBA(110, 120, 110) : (sel ? RGBA(255, 220, 90) : RGBA(220, 230, 220));
  if (sel) D2::frect(x - 20 * u, y - 4 * u, 560 * u, 38 * u, RGBA(255, 220, 90, 28));
  D2::text(gUi, label, x, y, 26 * u, c);
  if (val) {
    char b[96]; snprintf(b, sizeof b, sel && enabled && !strstr(label, ">>") ? "<  %s  >" : "%s", val);
    D2::text(gUi, b, x + 520 * u, y, 26 * u, c, 2);
  }
  y += 40 * u;
}

static void drawMenu() {
  float u = H / 1080.f;
  D2::begin(W, H);
  D2::gradV(0, 0, W * 0.5f, (float)H, RGBA(0, 0, 0, 200), RGBA(0, 0, 0, 200));
  D2::quad4(W * 0.5f, 0, W * 0.5f + 160 * u, 0, W * 0.5f + 160 * u, (float)H, W * 0.5f, (float)H, RGBA(0, 0, 0, 200), RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 200));
  float x = 90 * u, y = 70 * u;
  D2::text(gUi, "IRONWING", x, y, 84 * u, RGBA(235, 240, 235)); y += 92 * u;
  D2::text(gUi, "FLIGHT SIMULATOR", x, y, 30 * u, RGBA(150, 170, 150)); y += 70 * u;
  char b[64];
  bool heli = craftIds[mCraft] == M_AH64 || craftIds[mCraft] == M_UH60;
  const char* items[R_COUNT]; (void)items;
  menuLine(x, y, "MODE", modeNames[mMode], mSel == R_MODE, true, u);
  if (mMode == MD_BATTLE) menuLine(x, y, "PLAYERS", "On your network", false, false, u);
  else if (mMode == MD_DRONES) menuLine(x, y, "ENEMIES", "Waves of drones", false, false, u);
  else if (mMode == MD_ISLAND) {
    char is[64]; int n = 0; for (int i = 0; i < 24; i++) n += gProg.crystals >> i & 1;
    snprintf(is, sizeof is, "Last one (%d of 24 crystals)", n);
    menuLine(x, y, "ISLAND", oldIsle() ? is : "New", mSel == R_MTYPE, gProg.isle != 0, u);
  } else menuLine(x, y, "MISSION TYPE", mtNames[mMType], mSel == R_MTYPE, mMode == MD_MISSION, u);
  menuLine(x, y, "AIRCRAFT", craftNames[mCraft], mSel == R_CRAFT, true, u);
  menuLine(x, y, "TERRAIN", mMode == MD_BATTLE ? "Choose next" : themeNames[oldIsle() ? gProg.isleTheme : mTheme], mSel == R_THEME, mMode != MD_BATTLE && !oldIsle(), u);
  menuLine(x, y, "TIME OF DAY", todNames[mTod], mSel == R_TOD, true, u);
  menuLine(x, y, "WEATHER", wxNames[mWx], mSel == R_WX, true, u);
  y += 10 * u;
  menuLine(x, y, "GRAPHICS", qNames[gSet.quality], mSel == R_GFX, true, u);
  snprintf(b, sizeof b, "%d%%", (int)(gSet.renderScale * 100));
  menuLine(x, y, "RENDER SCALE", b, mSel == R_SCALE, true, u);
  menuLine(x, y, "DYNAMIC RESOLUTION", gSet.dynRes ? "On" : "Off", mSel == R_DYN, true, u);
  menuLine(x, y, "FLIGHT ASSIST", gSet.assist ? "On" : "Off", mSel == R_ASSIST, true, u);
  menuLine(x, y, "MOUSE STICK", gSet.mouseFlight ? "On" : "Off", mSel == R_MOUSE, true, u);
  menuLine(x, y, "INVERT PITCH", gSet.invertY ? "On" : "Off", mSel == R_INVERT, true, u);
  menuLine(x, y, "UNITS", gSet.metric ? "Metric" : "Aviation", mSel == R_UNITS, true, u);
  snprintf(b, sizeof b, "%d%%", (int)(gSet.volume * 100));
  menuLine(x, y, "VOLUME", b, mSel == R_VOL, true, u);
  y += 10 * u;
  snprintf(b, sizeof b, "%d credits", gProg.credits);
  menuLine(x, y, "HANGAR: UPGRADES  >>", b, mSel == R_HANGAR, true, u);
  menuLine(x, y, briefed() ? "BRIEFING  >>" : (mMode == MD_BATTLE ? "HOST OR JOIN  >>" : "TAKE OFF  >>"), nullptr, mSel == R_START, true, u);
  menuLine(x, y, "QUIT", nullptr, mSel == R_QUIT, true, u);
  // aircraft blurb
  const char* role = gDefs[craftIds[mCraft]].role;
  D2::text(gUi, role, W * 0.62f, H - 150 * u, 24 * u, RGBA(235, 235, 235), 0);
  D2::text(gUi, heli ? "Rotorcraft: collective on Shift/Ctrl, hover and land on pads" : "Fixed-wing: take off from the runway, land there or on any flat field", W * 0.62f, H - 118 * u, 20 * u, RGBA(170, 190, 170));
  D2::text(gUi, "Up/Down select   Left/Right change   Enter confirm   F11 fullscreen", x, H - 50 * u, 20 * u, RGBA(150, 165, 150));
  D2::flush();
}

static void drawBrief() {
  float u = H / 1080.f;
  D2::begin(W, H);
  float pw = 900 * u, ph = 640 * u, px = 60 * u, py = H * 0.5f - ph * 0.5f;
  D2::frect(px, py, pw, ph, RGBA(8, 14, 10, 220));
  D2::rect(px, py, pw, ph, 2 * u, RGBA(90, 255, 120, 160));
  float x = px + 40 * u, y = py + 30 * u;
  D2::text(gUi, "MISSION BRIEFING", x, y, 22 * u, RGBA(150, 200, 150)); y += 34 * u;
  D2::text(gUi, G.mission.title.c_str(), x, y, 46 * u, RGBA(255, 255, 255)); y += 66 * u;
  D2::textf(gUi, x, y, 22 * u, RGBA(200, 220, 200), 0, "Callsign: %s    Aircraft: %s", G.mission.callsign.c_str(), gDefs[G.craft].name); y += 40 * u;
  drawWrapped(G.mission.brief, x, y, pw - 80 * u, 24 * u, RGBA(235, 235, 235));
  y += wrappedHeight(G.mission.brief, pw - 80 * u, 24 * u) + 24 * u;
  D2::text(gUi, "OBJECTIVES", x, y, 20 * u, RGBA(150, 200, 150)); y += 30 * u;
  for (auto& o : G.mission.obj) {
    std::string t = "- " + o.text;
    drawWrapped(t, x, y, pw - 80 * u, 21 * u, RGBA(255, 230, 120));
    y += wrappedHeight(t, pw - 80 * u, 21 * u);
  }
  if (G.mission.timeLimit > 0) D2::textf(gUi, x, y + 10 * u, 21 * u, RGBA(255, 255, 255), 0, "Time limit: %d min", (int)(G.mission.timeLimit / 60));
  D2::text(gUi, "ENTER - start engines     ESC - back", px + pw * 0.5f, py + ph - 56 * u, 24 * u, RGBA(255, 220, 90), 1);
  D2::flush();
}

static void drawPauseMenu() {
  float u = H / 1080.f;
  D2::begin(W, H);
  D2::frect(0, 0, (float)W, (float)H, RGBA(0, 0, 0, 140));
  float x = W * 0.5f - 200 * u, y = H * 0.32f;
  D2::text(gUi, mpActive() ? "THE BATTLE GOES ON" : "PAUSED", W * 0.5f, y - 90 * u, 56 * u, RGBA(255, 255, 255), 1);
  std::string nc = std::string("NEXT AIRCRAFT:  <  ") + craftNames[mCraft] + "  >";
  const char* it[4] = {"RESUME", mpActive() ? nc.c_str() : "RESTART (new world)", mpActive() ? (mpHosting() ? "END BATTLE FOR EVERYONE" : "LEAVE BATTLE") : "MAIN MENU", "QUIT"};
  for (int i = 0; i < 4; i++) {
    uint32_t c = i == sPauseSel ? RGBA(255, 220, 90) : RGBA(220, 230, 220);
    D2::text(gUi, it[i], W * 0.5f, y, 32 * u, c, 1); y += 54 * u;
  }
  (void)x;
  D2::text(gUi, "W/S pitch  A/D roll  Q/E yaw  Shift/Ctrl (or PgUp/PgDn) throttle  Z full  C idle  G gear  X flaps  B brake", W * 0.5f, H - 180 * u, 20 * u, RGBA(180, 200, 180), 1);
  D2::text(gUi, "V or 1-7 camera view  M map  O mouse stick  Y assist  K autopilot  H HUD  RMB look  F11 fullscreen", W * 0.5f, H - 150 * u, 20 * u, RGBA(180, 200, 180), 1);
  D2::flush();
}

static bool sHelp = false;
static void drawHelp() {
  float u = H / 1080.f;
  D2::begin(W, H);
  float pw = 1240 * u, ph = 1078 * u, px = W * 0.5f - pw * 0.5f, py = H * 0.5f - ph * 0.5f;
  D2::frect(px, py, pw, ph, RGBA(6, 12, 9, 235));
  D2::rect(px, py, pw, ph, 2 * u, RGBA(90, 255, 120, 160));
  D2::text(gUi, "CONTROLS  (F1 to close)", px + 40 * u, py + 14 * u, 34 * u, RGBA(255, 255, 255));
  const char* L[] = {"W / Up", "S / Down", "A / D  (Left/Right)", "Q / E", "Shift or PgUp", "Ctrl or PgDn", "Z  /  C", "B (hold)", "J", "G", "X", "Mouse", "Right mouse (hold)", "O", "Y", "K"};
  const char* R[] = {"Nose down (push)", "Nose up (pull)", "Roll left / right", "Yaw (rudder) left / right", "Throttle up  (helicopter: raise collective)", "Throttle down  (helicopter: lower collective)", "Full throttle / idle", "Air brake in flight (slow down fast before a bend), wheel brakes on the ground", "Landing thrusters on / off (jets): slow down and settle gently, or rise straight up", "Landing gear up / down", "Flaps out / in", "Virtual stick (move to pitch/roll)", "Look around (cockpit view)", "Mouse stick on / off", "Flight assist (fly-by-wire) on / off", "Autopilot: hold heading and altitude"};
  float y = py + 60 * u;
  for (int i = 0; i < 16; i++) { D2::text(gUi, L[i], px + 40 * u, y, 20 * u, RGBA(255, 220, 90)); D2::text(gUi, R[i], px + 340 * u, y, 20 * u, RGBA(230, 235, 230)); y += 21 * u; }
  const char* L2[] = {"Space / Left click", "F", "U or middle click", "R  /  T", "V  or  1 - 7", "L", "M", "H", "P / Esc", "Backspace  /  Enter", "F11", "Mouse wheel", "N (hold)  /  I", "Tab (hold)  /  8", "Key above Tab + A / D"};
  const char* R2[] = {"Fire cannon (X-77: laser)", "Fire selected weapon", "Drone attack, battles: drop flares to fool homing missiles", "Change weapon / change target", "Camera: cockpit, clean, chase, close, orbit, tower, wingtip", "Landing helper: auto / choose airport / off", "Map", "Show / hide HUD", "Pause menu", "Tipped over: flip upright / respawn at base", "Fullscreen", "Zoom (orbit view)", "X-77 Nova: hyper boost / energy shield on or off", "Turn toward the selected target (battles: scores)  /  aiming scope on or off", "Sharp turn for tight canyon bends; also a mouse side button (not in battles)"};
  for (int i = 0; i < 15; i++) { D2::text(gUi, L2[i], px + 40 * u, y, 20 * u, RGBA(255, 220, 90)); D2::text(gUi, R2[i], px + 340 * u, y, 20 * u, RGBA(230, 235, 230)); y += 21 * u; }
  y += 6 * u;
  D2::text(gUi, "HOW TO LAND (jets)", px + 40 * u, y, 26 * u, RGBA(120, 255, 140)); y += 32 * u;
  const char* T[] = {
    "1. Line up with the runway about 5 km out at 300-500 m above ground. Follow the blue airport marker (L).",
    "2. Throttle back to about 30-40%, press G (gear down) and X (flaps out). Aim for 80-90 m/s (155-175 kt).",
    "3. Fly through the blue gates, green flight-path marker on the runway threshold. Small W/S taps change the descent; keep it near 3 degrees (about -4 to -5 m/s).",
    "4. Over the runway at about 10 m, ease throttle to idle (C) and raise the nose slightly (S) to soften the touchdown. Aim for under 3 m/s sink.",
    "5. After touchdown, hold B for brakes and keep the nose straight with Q / E. Stop completely to refuel and repair.",
    "Off-airport: any flat field works the same way. With the gear down the HUD rates the GROUND AHEAD; go around if it says ROUGH, TOO STEEP or WATER. Refuel only at an airbase."};
  for (auto t : T) { drawWrapped(t, px + 40 * u, y, pw - 80 * u, 21 * u, RGBA(230, 235, 230)); y += wrappedHeight(t, pw - 80 * u, 21 * u) + 4 * u; }
  D2::text(gUi, "Helicopters: ease the collective (Ctrl) to descend slowly and set down on a pad at under 2 m/s.", px + 40 * u, y + 6 * u, 21 * u, RGBA(160, 220, 255));
  D2::flush();
}

static void drawDebrief() {
  float u = H / 1080.f;
  D2::begin(W, H);
  D2::frect(0, 0, (float)W, (float)H, RGBA(0, 0, 0, 150));
  Mission& M = G.mission;
  float cx = W * 0.5f, y = H * 0.28f;
  D2::text(gUi, M.complete ? "MISSION COMPLETE" : "MISSION FAILED", cx, y, 64 * u, M.complete ? RGBA(120, 255, 120) : RGBA(255, 90, 80), 1); y += 90 * u;
  if (!M.complete) { D2::text(gUi, M.failReason.c_str(), cx, y, 30 * u, RGBA(255, 255, 255), 1); y += 50 * u; }
  D2::textf(gUi, cx, y, 28 * u, RGBA(235, 235, 235), 1, "Time %d:%02d      Score %d", (int)M.elapsed / 60, (int)M.elapsed % 60, G.score); y += 44 * u;
  D2::textf(gUi, cx, y, 28 * u, RGBA(255, 215, 110), 1, "Earned %d credits      Total %d", gPaid, gProg.credits); y += 64 * u;
  D2::text(gUi, "ENTER - main menu     R - new mission (same settings)", cx, y, 26 * u, RGBA(255, 220, 90), 1);
  D2::flush();
}

static void adjust(int dir) {
  switch (mSel) {
    case R_MODE: mMode = (mMode + MD_COUNT + dir) % MD_COUNT; break;
    case R_MTYPE: if (mMode == MD_ISLAND) mIsle ^= 1; else if (mMode == MD_MISSION) mMType = (mMType + NMT + dir) % NMT; break;
    case R_CRAFT: mCraft = (mCraft + NCRAFT + dir) % NCRAFT; G.craft = craftIds[mCraft]; placePlayer(true); break;
    case R_THEME: mTheme = (mTheme + 4 + dir) % 4; break;
    case R_TOD: mTod = (mTod + 4 + dir) % 4; break;
    case R_WX: mWx = (mWx + 4 + dir) % 4; break;
    case R_GFX: gSet.quality = clampf(gSet.quality + dir, 0, 3); gWorld.setQuality(gSet.quality); break;
    case R_SCALE: gSet.renderScale = clampf(gSet.renderScale + dir * 0.05f, 0.5f, 1.f); applyScale(gSet.renderScale); break;
    case R_DYN: gSet.dynRes = !gSet.dynRes; break;
    case R_ASSIST: gSet.assist = !gSet.assist; break;
    case R_MOUSE: gSet.mouseFlight = !gSet.mouseFlight; break;
    case R_INVERT: gSet.invertY = !gSet.invertY; break;
    case R_UNITS: gSet.metric = !gSet.metric; break;
    case R_VOL: gSet.volume = clampf(gSet.volume + dir * 0.1f, 0.f, 1.f); break;
  }
}

static bool selectable(int i) { return !(i == R_MTYPE && mMode != MD_MISSION && !(mMode == MD_ISLAND && gProg.isle)) && !(i == R_THEME && (mMode == MD_BATTLE || oldIsle())); }
// ------------------------------------------------------------------ multiplayer
static void openLobby(const std::string& status) {
  sState = ST_LOBBY; sMapOn = false; sPauseMenu = false; G.paused = false;
  SDL_SetRelativeMouseMode(SDL_FALSE); SDL_StartTextInput();
  Lobby& l = gLobby; l.craft = mCraft; l.tod = mTod; l.wx = mWx; l.theme = mTheme; l.status = status; l.connecting = false;
  mpSearch(true);
}
static void closeLobby() { mpSearch(false); SDL_StopTextInput(); gLobby.connecting = false; sState = ST_MENU; }
static void buildBattle() {   // the same world on every computer, from the host's settings
  const MpConfig& c = mpConfig();
  loadingScreen("JOINING THE BATTLE");
  startBattleWorld(c.seed, craftIds[mCraft], c.tod, c.wx, c.theme); buildMapTexture();
  G.msgs.clear(); gLookYaw = gLookPitch = 0;
  SDL_StopTextInput(); gLobby.connecting = false;
  mpWorldReady();
  sState = ST_FLY; sMapOn = false; sPauseMenu = false; G.paused = false;
  G.view = gModels[G.craft].hasCockpit ? 0 : 1;
  SDL_SetRelativeMouseMode(SDL_TRUE);
}
static void battleRespawn() {
  int craft = craftIds[mCraft];
  mpSpawn(craft);
  G.view = gModels[craft].hasCockpit ? (G.view == 1 ? 0 : G.view) : (G.view == 0 ? 1 : G.view);
}
static void startHost() {
  Lobby& l = gLobby; MpConfig c;
  c.seed = (uint32_t)(SDL_GetPerformanceCounter() % 100000 + 1); c.theme = l.theme == 3 ? (int)(hash32(c.seed) % 3) : l.theme;
  c.tod = l.tod; c.wx = l.wx; c.teams = l.teams; c.killLimit = gKillLimits[l.limit];
  std::string err;
  if (mpHost(c, l.name, craftIds[mCraft], err)) buildBattle(); else { l.status = err; mpSearch(true); }
}
static void startJoin() {
  Lobby& l = gLobby; std::string err;
  if (mpJoin(l.addr, l.name, craftIds[mCraft], err)) { l.connecting = true; l.status = "Connecting to " + l.addr + "..."; }
  else { l.status = err; mpSearch(true); }
}
static void lobbyAction(int a) {
  Lobby& l = gLobby;
  mCraft = l.craft; mTod = l.tod; mWx = l.wx; mTheme = l.theme;
  if (a == LB_BACK) { lobbySave(); closeLobby(); }
  else if (a == LB_HOST) { lobbySave(); startHost(); }
  else if (a == LB_JOIN) { lobbySave(); startJoin(); }
  else if (a == LB_CANCEL) { mpLeave(); l.connecting = false; l.status.clear(); mpSearch(true); }
}

// ------------------------------------------------------------------ hangar
static int sUpSel = 0; static std::string sUpMsg;
static void drawHangar() {
  float u = H / 1080.f, x = 90 * u, y = 70 * u, w = 860 * u;
  D2::begin(W, H);
  D2::frect(0, 0, x + w + 60 * u, (float)H, RGBA(0, 0, 0, 205));
  D2::text(gUi, "HANGAR", x, y, 64 * u, RGBA(235, 240, 235));
  D2::textf(gUi, x + w, y + 22 * u, 34 * u, RGBA(255, 215, 110), 2, "%d CREDITS", gProg.credits); y += 84 * u;
  D2::text(gUi, "Upgrades work on all your aircraft, except in battles against people.", x, y, 19 * u, RGBA(150, 170, 150)); y += 46 * u;
  for (int i = 0; i < UP_COUNT; i++) {
    bool sel = i == sUpSel; int l = gProg.up[i], cost = upgradeCost(l); bool can = l < UP_MAX && gProg.credits >= cost;
    if (sel) D2::frect(x - 20 * u, y - 8 * u, w + 40 * u, 78 * u, RGBA(255, 220, 90, 28));
    D2::text(gUi, kUpgrades[i].name, x, y, 28 * u, sel ? RGBA(255, 220, 90) : RGBA(220, 230, 220));
    for (int k = 0; k < UP_MAX; k++) { float bx = x + 420 * u + k * 62 * u; if (k < l) D2::frect(bx, y + 6 * u, 52 * u, 18 * u, RGBA(90, 255, 120)); D2::rect(bx, y + 6 * u, 52 * u, 18 * u, 2 * u, RGBA(150, 170, 150)); }
    if (l >= UP_MAX) D2::text(gUi, "COMPLETE", x + w, y, 26 * u, RGBA(120, 255, 140), 2); else D2::textf(gUi, x + w, y, 26 * u, can ? RGBA(255, 215, 110) : RGBA(150, 130, 110), 2, "%d", cost);
    D2::text(gUi, kUpgrades[i].what, x, y + 36 * u, 19 * u, RGBA(160, 175, 160)); y += 86 * u;
  }
  if (!sUpMsg.empty()) D2::text(gUi, sUpMsg.c_str(), x, y + 4 * u, 24 * u, RGBA(255, 220, 90));
  D2::textf(gUi, x, H - 112 * u, 20 * u, RGBA(170, 190, 170), 0, "Flown so far: %d missions, %d crystals, %d places found", gProg.missions, gProg.totalCrystals, gProg.totalPlaces);
  D2::text(gUi, "Earn credits with missions, drone waves, crystals and discoveries.", x, H - 84 * u, 20 * u, RGBA(170, 190, 170));
  D2::text(gUi, "Up/Down select   Enter buy   Esc back", x, H - 50 * u, 20 * u, RGBA(150, 165, 150));
  D2::flush();
}
static void hangarKey(SDL_Keycode k) {
  if (k == SDLK_ESCAPE || k == SDLK_BACKSPACE) { sUpMsg.clear(); sState = ST_MENU; placePlayer(true); }   // the parked aircraft gets the new parts too
  else if (k == SDLK_UP) { sUpSel = (sUpSel + UP_COUNT - 1) % UP_COUNT; sUpMsg.clear(); }
  else if (k == SDLK_DOWN) { sUpSel = (sUpSel + 1) % UP_COUNT; sUpMsg.clear(); }
  else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) {
    int l = gProg.up[sUpSel], need = upgradeCost(l) - gProg.credits;
    if (l >= UP_MAX) sUpMsg = "This upgrade is complete";
    else if (buyUpgrade(sUpSel)) sUpMsg = std::string(kUpgrades[sUpSel].name) + " UPGRADED TO LEVEL " + std::to_string(l + 1);
    else sUpMsg = "You need " + std::to_string(need) + " more credits";
  }
}

static void menuKey(SDL_Keycode k) {
  if (k == SDLK_UP) { mSel = (mSel + R_COUNT - 1) % R_COUNT; while (!selectable(mSel)) mSel--; }
  else if (k == SDLK_DOWN) { mSel = (mSel + 1) % R_COUNT; while (!selectable(mSel)) mSel++; }
  else if (k == SDLK_LEFT) adjust(-1);
  else if (k == SDLK_RIGHT) adjust(1);
  else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) {
    if (mSel == R_START && mMode == MD_BATTLE) openLobby("");
    else if (mSel == R_START) {
      rebuildWorld(briefed(), true);
      if (briefed()) sState = ST_BRIEF; else startFlight();
    } else if (mSel == R_HANGAR) sState = ST_HANGAR;
    else if (mSel == R_QUIT) sRun = false;
    else adjust(1);
  }
}

static void flyKey(SDL_Keycode k, bool* keysDown) {
  (void)keysDown;
  Unit* p = playerUnit();
  if (k == SDLK_BACKSPACE) { playerFlipUpright(); return; }
  if (mpActive()) {
    if (k == SDLK_u) { mpPlayerFlare(); return; }
    if (!p && (k == SDLK_LEFT || k == SDLK_RIGHT)) { mCraft = (mCraft + NCRAFT + (k == SDLK_RIGHT ? 1 : -1)) % NCRAFT; return; }
    if (playerTipped() && (k == SDLK_RETURN || k == SDLK_KP_ENTER)) { battleRespawn(); return; }   // not counted as a loss
    if (!p && (k == SDLK_RETURN || k == SDLK_KP_ENTER)) { if (mpRespawnWait() <= 0) battleRespawn(); return; }
    if (k == SDLK_ESCAPE || k == SDLK_p) {   // a menu, but nobody can stop the battle
      if (k == SDLK_ESCAPE && sMapOn) sMapOn = false;
      else { sPauseMenu = !sPauseMenu; sPauseSel = 0; SDL_SetRelativeMouseMode(sPauseMenu ? SDL_FALSE : SDL_TRUE); }
      return;
    }
  }
  switch (k) {
    case SDLK_ESCAPE:
      if (sMapOn) sMapOn = false;
      else { sPauseMenu = !sPauseMenu; G.paused = sPauseMenu; sPauseSel = 0; SDL_SetRelativeMouseMode(sPauseMenu ? SDL_FALSE : SDL_TRUE); }
      break;
    case SDLK_p: sPauseMenu = !sPauseMenu; G.paused = sPauseMenu; sPauseSel = 0; SDL_SetRelativeMouseMode(sPauseMenu ? SDL_FALSE : SDL_TRUE); break;
    case SDLK_m: sMapOn = !sMapOn; break;
    case SDLK_F1: sHelp = !sHelp; break;
    case SDLK_f: playerFireWeapon(); break;
    case SDLK_r: playerCycleWeapon(); break;
    case SDLK_t: playerCycleTarget(false); break;
    case SDLK_g: playerToggleGear(); break;
    case SDLK_i: playerToggleShield(); break;
    case SDLK_u: playerFlare(); break;
    case SDLK_l: playerCycleNav(); break;
    case SDLK_j: playerToggleThrusters(); break;
    case SDLK_x: if (p && p->kind != K_HELI) { p->flaps = !p->flaps; addMsg(p->flaps ? "FLAPS OUT" : "FLAPS UP", 0xFF80FF80u); } break;
    case SDLK_v: case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_5: case SDLK_6: case SDLK_7: {
      G.view = k == SDLK_v ? (G.view + 1) % NUM_VIEWS : (int)(k - SDLK_1);
      gLookYaw = gLookPitch = 0;
      addMsg(std::string("VIEW: ") + gViewNames[G.view], 0xFFFFFFFFu);
      break;
    }
    case SDLK_8: if (p) G.scope = !G.scope; break;
    case SDLK_o: gSet.mouseFlight = !gSet.mouseFlight; addMsg(gSet.mouseFlight ? "MOUSE STICK ON" : "MOUSE STICK OFF"); break;
    case SDLK_y: gSet.assist = !gSet.assist; addMsg(gSet.assist ? "FLIGHT ASSIST ON" : "FLIGHT ASSIST OFF"); break;
    case SDLK_h: G.hudOn = !G.hudOn; break;
    case SDLK_k:
      if (p && !p->onGround) {
        G.autopilot = !G.autopilot;
        if (G.autopilot) {
          V3 f = qfwd(p->q); G.apHdg = atan2f(f.x, -f.z); G.apAlt = std::max(p->pos.y, p->kind == K_HELI ? p->pos.y : 200.f); G.apSpd = std::max(p->speed, p->kind == K_HELI ? 0.f : 110.f);
          if (p->kind == K_HELI) G.apSpd = 0;
        }
        addMsg(G.autopilot ? "AUTOPILOT ON" : "AUTOPILOT OFF", 0xFFFFC040u);
      }
      break;
    case SDLK_RETURN: case SDLK_KP_ENTER:
      if (G.mission.type == MT_FREE && ((!p && G.respawn) || playerTipped())) {
        G.respawn = false;
        placePlayer(true);
        startFlight();
      }
      break;
    case SDLK_F11: {
      gSet.fullscreen = !gSet.fullscreen;
      SDL_SetWindowFullscreen(sWin, gSet.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
      break;
    }
  }
}

static void handleSoundEvents() {
  for (auto& s : G.sounds) {
    float d = dist(gCam.pos, s.pos);
    float v = s.vol * sat(1.f - d / 8000.f);
    if (s.type == 1) audioBoom(v);
    else if (s.type == 2) audioThud(v);          // cannon: soft low thump
    else if (s.type == 3) audioBoom(v * 0.6f);   // launch whoosh
  }
  G.sounds.clear();
}

static void updateAudio(float dt) {
  (void)dt;
  AudioParams a;
  a.master = gSet.volume * (G.paused ? 0.3f : 1.f);
  Unit* p = playerUnit();
  if (p && sState == ST_FLY) {
    if (p->kind == K_HELI) { a.rotor = p->rotorSpd * (0.65f + 0.35f * p->coll); a.jet = 0.12f * p->rotorSpd; }
    else { a.jet = (0.32f + 0.68f * std::max(p->throttle, p->liftPos * 0.9f)) * (p->fuel > 0 ? 1.f : 0.f); a.ab = std::max(p->ab, 1.7f * p->boostVis); }
    if (p->beamOn) a.laser = 1.f;
    a.ab = std::max(a.ab, 0.8f * fabsf(p->sharpVis)); a.wind = sat(p->speed / 200.f + (p->onGround ? 0.f : 0.3f * p->brakePos));
    a.stall = (p->stalled && !p->onGround && p->kind != K_HELI) ? 1.f : 0.f;
    a.pullup = (!p->onGround && p->agl < 300.f && p->vspeed < -p->agl * 0.35f) ? 1.f : 0.f;
    a.gear = (!p->onGround && p->agl < 200.f && p->gearPos < 0.5f && p->speed < 90.f && p->kind != K_HELI) ? 1.f : 0.f;
    float md; if (mpMissileWarning(&md)) a.missile = clampf(1.f - md / 3000.f, 0.05f, 1.f);
    a.muffle = G.view <= 1 ? 0.5f : 0.f;
    static bool wasGround = true; static float lastVs = 0;
    if (p->onGround && !wasGround && lastVs < -1.5f) audioThud(sat(-lastVs / 6.f));
    wasGround = p->onGround; lastVs = p->vspeed;
  } else if (p) {
    a.jet = 0.0f;
  }
  audioSet(a); audioCheck();
}

static void restartFlight() {
  rebuildWorld(briefed(), true);
  if (briefed()) sState = ST_BRIEF; else startFlight();
}

// Flies by itself so battles can be tested with several copies of the game (--mpbot)
static bool testPilot(int kind, float dt) {
  Unit* u = playerUnit();
  static float lt = 0; static int fired = 0;
  if (sTime - lt > 2.f) {
    lt = sTime; const MpPlayer* p = mpPlayers();
    printf("t=%.0f up %.1f me %d hp %.0f shots %d frame %.1f ms |", sTime, u ? qup(u->q).y : 0.f, mpMe(), u ? u->hp : 0.f, fired, sFrameAvg);
    for (int i = 0; i < MP_MAX; i++) if (p[i].used) {
      Unit* q = i == mpMe() ? u : U(p[i].unit); double la = 0, lo = 0; if (q) { la = q->pos.x; lo = q->pos.z; }
      printf(" %s team%d k%d d%d ping%d %s(%.0f,%.0f,%.0f)", p[i].name.c_str(), p[i].team, p[i].kills, p[i].deaths, p[i].ping, p[i].alive ? "" : "DEAD", la, lo, q ? q->pos.y : 0.f);
    }
    if (G.mission.type == MT_DRONES) { int n = 0; for (auto& c : G.units) n += c.alive && isDrone(c); printf(" wave %d drones %d kills %d flares %d gun %d msl %d shield %d%s", G.wave, n, G.kills, G.flares, u ? u->ammo[W_GUN] : 0, u ? u->ammo[W_SRAAM] : 0, u ? u->shieldOn : 0, G.mission.complete ? " WON" : (G.mission.failed ? " LOST" : "")); }
    printf("\n"); fflush(stdout);
  }
  if (!u) { if (mpActive() && mpRespawnWait() <= 0) battleRespawn(); return false; }
  if (kind == 3) return false;                             // only reports
  { static float mr = 0; if (kind >= 7 && sTime - mr > 5) { mr = sTime; V3 q; printf("MISSION t=%.0f %s | hp %.0f crystals left %d credits %d%s\n", sTime, G.mission.obj.empty() ? "" : [] { for (auto& o : G.mission.obj) if (!o.status) return o.text.c_str(); return "all done"; }(), u->hp, crystalsLeft(u->pos, q), gProg.credits, G.mission.complete ? " DONE" : G.mission.failed ? " FAILED" : ""); fflush(stdout); } }
  if (kind == 8) {                                         // set down at each goal in turn, to test that a helicopter can stand there
    static int at = -1; static double t0 = 0; int k = 0; while (k < (int)G.mission.obj.size() && G.mission.obj[k].status) k++;
    if (k < (int)G.mission.obj.size() && k != at) { at = k; t0 = sTime; u->pos = G.mission.obj[k].pos + V3(20, 0, 0); u->pos.y = gWorld.groundAt(u->pos.x, u->pos.z) + 12.f; u->q = Q(); u->vel = u->w = V3(); u->rotorSpd = 1; float b, t; printf("AT GOAL %d, slope %.3f roof %s\n", k, gWorld.normalAt(u->pos.x, u->pos.z).y, gWorld.roofAt(u->pos.x, u->pos.z, b, t) ? "yes" : "no"); }
    float vs = u->agl < 6.f ? -0.8f : -2.5f; u->cPitch = u->cRoll = u->cYaw = 0; u->assist = true; u->cColl = clampf(u->cColl + (vs - u->vspeed) * 0.4f * dt, 0.f, 1.f); if (u->onGround) u->cColl = 0;
    return false;
  }
  if (kind == 7 || kind == 9) {                            // 9 also uses the air brake and sharp turns. Follows a canyon with the real controls, looking ahead like a person
    float s, d; const Canyon* c = gWorld.nearestCanyon(u->pos, s, d); if (!c) return false;
    static float worst = 0, lastS = -1; static double pt = 0;
    float V = std::max(u->speed, 20.f), look = u->kind == K_HELI ? 70.f + V * 1.2f : V * 1.15f + 40.f; if (s + look > c->length()) { if (lastS >= 0) printf("CANYON END %s t=%.0f hp %.0f worst offset %.0f\n", c->name, sTime, u->hp, worst); lastS = -1; autopilotStep(*u, 900.f, 0.f, 180.f, dt); return false; }
    lastS = s; worst = std::max(worst, fabsf(d));
    V3 aim = c->at(s + look), f = c->dir(s + look), side(-f.z, 0, f.x); float off = 0;
    for (auto& q : c->spires) for (float a = 0.f; a < V * 3.5f; a += 20.f) { V3 p = c->at(s + a), e = c->dir(s + a), sd(-e.z, 0, e.x), v(q.x - p.x, 0, q.z - p.z); if (fabsf(dot(v, e)) < 20.f && len(v) < 200.f) { float k = dot(v, sd); off = k > 0 ? std::min(0.f, k - 105.f) : std::max(0.f, k + 105.f); a = 1e9f; } }
    static float offS = 0; offS += (off - offS) * sat(dt * 2.f);
    V3 cr; bool toCr = false; if (crystalsLeft(u->pos, cr)) for (auto& k : gCrystals) { float ks, kd; if (k.got || gWorld.nearestCanyon(k.pos, ks, kd) != c || fabsf(kd) > c->halfWidth(ks) || ks < s + 60.f || ks > s + V * 3.f) continue; cr = k.pos; toCr = true; break; }
    aim += side * offS; aim.y = std::max(78.f, gWorld.groundAt(aim.x, aim.z) + 60.f);
    if (toCr) aim = u->pos + norm(cr - u->pos) * look;
    Unit ghost; ghost.type = u->type; ghost.pos = aim; ghost.vel = u->vel; ghost.pos.y -= 0.5f * 9.81f * powf(dist(aim, u->pos) / 900.f, 2.f);
    chaseSteer(*u, ghost, 0.9f, dt, -1e6f);
    if (u->kind == K_HELI) u->cPitch = clampf((V - 48.f) * 0.05f, -0.7f, 0.5f);
    if (u->kind == K_JET) u->cThrottle = clampf(0.55f + ((u->type == M_A10 ? 135.f : 165.f) - V) * 0.03f, 0.f, 1.f);
    if (kind == 9) {
      static bool on = false; V3 w = aim - u->pos; float turn = wrapPi(atan2f(w.x, -w.z) - atan2f(u->vel.x, -u->vel.z)); on = fabsf(turn) > (on ? 0.06f : 0.20f);
      u->sharpOn = on; u->sharp = turn > 0 ? 1.f : -1.f; if (on) u->cPitch = clampf((aim.y - u->pos.y) * 0.02f, -0.6f, 0.6f);
      u->brake = V > 200.f && u->kind == K_JET;
      if (u->kind == K_HELI && on) { u->cRoll = u->sharp * 0.5f; u->cYaw = 0; }
    }
    static float mt = 0; mt -= dt; if (G.locked && mt < 0 && u->ammo[W_SRAAM] > 0) { mt = 1.f; G.weapon = W_SRAAM; if (playerFireWeapon()) fired++; }
    if (sTime - pt > 5) { pt = sTime; printf("CANYON %s s %.0f of %.0f offset %.0f alt %.0f spd %.0f g %.1f hp %.0f dark %.2f fps %.0f\n", c->name, s, c->length(), d, u->pos.y, V, u->gload, u->hp, gWorld.darkAt(u->pos), 1000.f / std::max(sFrameAvg, 0.1f)); fflush(stdout); }
    return false;
  }
  if (kind >= 5) {                                         // flies with the real controls: 5 holds Tab, 6 is a clumsier person without it
    if (u->onGround) return false;
    Unit* t = U(G.target); if (!t || !t->alive || t->team != T_ENEMY) { autopilotStep(*u, 1200.f, 0.f, 180.f, dt); return false; }
    static float cp = 0, cr = 0; static double q = 0, all = 0, ahead = 0, behind = 0;
    chaseSteer(*u, *t, kind == 5 ? 1.f : 0.7f, dt);
    bool low = false; for (float s = 1; s <= 5; s++) { V3 q = u->pos + u->vel * s; low |= q.y < std::max(gWorld.groundAt(q.x, q.z), 0.f) + 110.f; }   // a person pulls up too
    if (kind == 6 && !low) { float k = 1.f - expf(-dt * 4.f); cp += (u->cPitch * 0.7f - cp) * k; cr += (u->cRoll * 0.7f - cr) * k; u->cPitch = cp + 0.06f * sinf(sTime * 1.9f); u->cRoll = cr + 0.08f * sinf(sTime * 1.3f); u->cYaw = 0; }
    V3 aim = norm(gunAim(*u, *t) - u->pos); float d = dist(t->pos, u->pos);
    all += dt; for (auto& c : G.units) if (c.alive && isDrone(c) && dist(c.pos, u->pos) < 1500.f) { V3 v = norm(c.pos - u->pos); if (dot(v, qfwd(u->q)) > 0.8f) ahead += dt; else if (dot(v, qfwd(u->q)) < -0.5f && dot(qfwd(c.q), v) < -0.8f) behind += dt; }
    if (sTime - q > 10) { q = sTime; printf("RATE turn %.2f spd %.0f g %.1f | drone-seconds ahead %.0f on tail %.0f of %.0f\n", len(u->w), u->speed, u->gload, ahead, behind, all); }
    static float mc = 0; mc -= dt; if (G.locked && mc < 0 && u->ammo[W_SRAAM] > 0) { mc = kind == 5 ? 5.f : 8.f; G.weapon = W_SRAAM; if (playerFireWeapon()) fired++; }
    if (mpMissileWarning() && fmodf(sTime, kind == 5 ? 1.5f : 3.f) < 0.05f) playerFlare();
    return d < (hasPowers(u->type) ? 2500.f : 1100.f) && dot(aim, qfwd(u->q)) > (kind == 5 ? 0.9997f : 0.9990f);
  }
  u->fuel = 3000; bool heli = u->kind == K_HELI, shoot = false; V3 want = qfwd(u->q); Unit* t = nullptr;
  if (kind == 1) for (auto& c : G.units) if (c.alive && c.team == T_ENEMY && (!t || dist(c.pos, u->pos) < dist(t->pos, u->pos))) t = &c;
  if (t) { want = norm(t->pos + t->vel * (dist(t->pos, u->pos) / 1100.f) - u->pos); G.target = t->id; shoot = dot(want, qfwd(u->q)) > 0.998f && dist(t->pos, u->pos) < 1300.f; if (dist(t->pos, u->pos) < 60.f) want = norm(want + V3(0, 1.5f, 0)); }
  else { V3 f = qfwd(u->q); want = norm(V3(f.x, 0, f.z) + qright(u->q) * (kind == 4 ? 0.12f * sinf(sTime * 0.3f) : 0.35f)); }
  if (u->agl < 150.f) want = norm(want + V3(0, 1.f, 0));
  u->q = qslerp(u->q, qlook(want), 1.f - expf(-dt * (t ? 15.f : 1.5f))); u->w = V3(); u->vel = qfwd(u->q) * (heli ? 55.f : t && dist(t->pos, u->pos) < 400.f ? 120.f : 170.f);   // stay behind the target u->wantGear = heli;
  if (t && G.locked && fmodf(sTime, 5.f) < 0.05f) { G.weapon = W_SRAAM; if (playerFireWeapon()) fired++; }
  if (mpMissileWarning() && fmodf(sTime, 1.5f) < 0.05f) playerFlare();
  return shoot;
}

int main(int argc, char** argv) {
  platformStart();
  bool fullscreen = false; int quality = -1;
  int autoHost = -1, autoBot = 0; const char *autoJoin = nullptr, *autoName = nullptr; bool autoLobby = false, autoTip = false; int autoWave = 0; float autoCan = -1; int autoUp = 0; int autoPower = 0;
  bool autoFire = false; bool autoMap = false; bool autoRebuild = false; bool autoLand = false; int autoView = -1; bool autoTakeoff = false; int autoMode = -1, autoCraft = -1, autoType = 0, autoFrames = 0, autoAlt = 0; float autoSpeed = 0; bool autoAir = false;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--shot") && i + 1 < argc) sShot = argv[++i];
    else if (!strcmp(argv[i], "--frame")) sShotFrame = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--w")) W = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--h")) H = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--q")) quality = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--fullscreen")) fullscreen = true;
    else if (!strcmp(argv[i], "--auto")) autoMode = atoi(argv[++i]);          // 0 island, 1 mission, 2 drone attack
    else if (!strcmp(argv[i], "--craft")) autoCraft = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--mtype")) autoType = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--air")) autoAir = true;
    else if (!strcmp(argv[i], "--takeoff")) autoTakeoff = true;
    else if (!strcmp(argv[i], "--land")) autoLand = true;
    else if (!strcmp(argv[i], "--rebuild")) autoRebuild = true;
    else if (!strcmp(argv[i], "--map")) autoMap = true;
    else if (!strcmp(argv[i], "--fire")) autoFire = true;
    else if (!strcmp(argv[i], "--view")) autoView = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--tod")) mTod = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--wx")) mWx = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--theme")) mTheme = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--frames")) autoFrames = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--ualt")) autoAlt = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--mphost")) autoHost = atoi(argv[++i]);       // add up: 1 teams, 4 no kill limit
    else if (!strcmp(argv[i], "--mpjoin")) autoJoin = argv[++i];
    else if (!strcmp(argv[i], "--mpname")) autoName = argv[++i];
    else if (!strcmp(argv[i], "--mpbot")) autoBot = atoi(argv[++i]);         // test pilot: 1 attacks, 2 flies circles, 3 only prints, 4 flies nearly straight, 5 and 6 fly with the real controls, 7 follows a canyon
    else if (!strcmp(argv[i], "--wave")) autoWave = atoi(argv[++i]);       // test: first drone wave
    else if (!strcmp(argv[i], "--canyon")) autoCan = atof(argv[++i]);      // test: start inside a canyon, number * 100000 + metres along it
    else if (!strcmp(argv[i], "--upgrades")) autoUp = atoi(argv[++i]) + 1; // test: every upgrade at this level
    else if (!strcmp(argv[i], "--tip")) autoTip = true;                    // test: start upside down
    else if (!strcmp(argv[i], "--power")) autoPower = atoi(argv[++i]);     // test, add up: 1 boost, 2 shield, 4 laser
    else if (!strcmp(argv[i], "--lobby")) autoLobby = true;
    else if (!strcmp(argv[i], "--uspeed")) autoSpeed = atof(argv[++i]);
  }
  SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_MODE_WARP, "0");
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) { platformError("The game could not start", SDL_GetError()); return 1; }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
  sWin = SDL_CreateWindow("IRONWING Flight Simulator", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, flags);
  if (!sWin) { platformError("Could not open a window", SDL_GetError()); return 1; }
  SDL_GLContext ctx = SDL_GL_CreateContext(sWin);
  if (!ctx) { platformError("This game needs a graphics card and driver with OpenGL 4.5", SDL_GetError()); return 1; }
  glewExperimental = GL_TRUE; glewInit();
  if (!glClipControl || !glDrawElementsInstanced) { platformError("This game needs a graphics card and driver with OpenGL 4.5", (const char*)glGetString(GL_VERSION)); return 1; }
  fprintf(stderr, "graphics: %s, OpenGL %s\n", (const char*)glGetString(GL_RENDERER), (const char*)glGetString(GL_VERSION));
  SDL_GL_GetDrawableSize(sWin, &W, &H);
  SDL_GL_SetSwapInterval(gSet.vsync ? 1 : 0);
  glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
  if (quality >= 0) gSet.quality = quality;
  gfxInit();
  gHud.load("assets/hud.ttf", 40); gUi.load("assets/hud.ttf", 44);
  D2::init();
  gPost.init();
  modelsInit();
  initDefs();
  initWeapons();
  renderInit();
  audioInit();
  gWorld.initGL(gSet.quality);
  if (autoMode >= 0 || autoHost >= 0 || autoJoin) gProgSave = false; else progressLoad();
  if (autoUp) { gProg.credits = 1500; for (int& v : gProg.up) v = autoUp - 1; }
  lobbyLoad(); if (autoName) gLobby.name = autoName;
  sCurScale = gSet.renderScale;
  gPost.resize(W, H, sCurScale);
  mCraft = 0;
  if (autoCraft >= 0) mCraft = autoCraft;
  G.craft = craftIds[mCraft];
  if (autoMode >= 0) {
    mMode = autoMode; mMType = autoType;
    rebuildWorld(briefed());
    startFlight();
    if (autoWave) G.wave = autoWave - 1;
    if (autoAir) {
      placePlayer(false);
      Unit* p = playerUnit();
      if (p) {
        if (autoAlt) p->pos.y = autoAlt;
        if (autoCan >= 900000.f && !G.mission.obj.empty()) { float s, d; auto* c = gWorld.nearestCanyon(G.mission.obj[0].pos, s, d); if (c) autoCan = (c - &gWorld.canyons[0]) * 100000.f + fmodf(autoCan, 100000.f); }   // 9: the canyon of the mission
        if (autoCan >= 0 && (int)(autoCan / 100000.f) < (int)gWorld.canyons.size()) {
          auto& c = gWorld.canyons[(int)(autoCan / 100000.f)]; float s = fmodf(autoCan, 100000.f);
          p->pos = c.at(s); p->pos.y = 80.f; p->q = qlook(c.dir(s)); p->vel = qfwd(p->q) * 165.f;
        }
        if (autoSpeed > 0) p->vel = qfwd(p->q) * autoSpeed;
        if (p->kind == K_HELI) { p->vel = V3(); p->rotorSpd = 1; }
        else { p->throttle = p->cThrottle = 0.7f; }
      }
    }
  } else rebuildWorld(false);
  if (autoHost >= 0) { gLobby.teams = autoHost & 1; gLobby.limit = autoHost & 4 ? 4 : 0; gLobby.theme = 0; gLobby.tod = mTod; gLobby.wx = mWx; startHost(); }
  else if (autoJoin) { openLobby(""); gLobby.addr = autoJoin; startJoin(); }
  else if (autoLobby) openLobby("");
  if (autoLand && playerUnit()) {
    Unit* p = playerUnit(); Base& b = G.bases[0];
    V3 ax(sinf(b.yaw), 0, cosf(b.yaw));
    float spd = p->type == M_A10 ? 75.f : 85.f;
    p->pos = b.pos - ax * 4200.f; p->pos.y = b.groundY + 230.f;
    p->q = qeuler(b.yaw + PI, 0, 0); p->vel = qfwd(p->q) * spd;
    p->wantGear = true; p->gearPos = 1; p->flaps = true; p->throttle = p->cThrottle = 0.4f;
    autoTakeoff = false; autoLand = true;
  }
  if (autoTip && playerUnit()) { Unit* p = playerUnit(); p->q = qmul(p->q, qaxis(V3(0, 0, 1), PI)); p->pos.y += 1.f; }
  if (autoMap) sMapOn = true;
  if (autoView >= 0) G.view = autoView;
  if (autoMode >= 0) sState = ST_FLY;
  if (sState == ST_MENU) SDL_SetRelativeMouseMode(SDL_FALSE);

  auto last = std::chrono::steady_clock::now();
  int frame = 0;
  float mdx = 0, mdy = 0;
  float dynTimer = 0;
  while (sRun) {
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - last).count();
    last = now;
    float rawDt = dt;
    dt = std::min(dt, 0.05f);
    sFrameAvg = sFrameAvg * 0.95f + rawDt * 1000.f * 0.05f;
    sTime += dt;
    mdx = mdy = 0;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) sRun = false;
      else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
        SDL_GL_GetDrawableSize(sWin, &W, &H);
        gPost.resize(W, H, sCurScale);
      } else if (e.type == SDL_MOUSEMOTION && sState == ST_FLY && !G.paused) {
        bool rmb = SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_RIGHT);
        if (rmb || G.view == 4) {
          if (G.view == 4) { gOrbitYaw -= e.motion.xrel * 0.005f; gOrbitPitch = clampf(gOrbitPitch + e.motion.yrel * 0.005f, -0.3f, 1.4f); }
          else { gLookYaw = clampf(gLookYaw - e.motion.xrel * 0.004f, -2.6f, 2.6f); gLookPitch = clampf(gLookPitch - e.motion.yrel * 0.004f, -1.2f, 1.4f); }
        } else { mdx += e.motion.xrel; mdy += e.motion.yrel; }
      } else if (e.type == SDL_TEXTINPUT && sState == ST_LOBBY) {
        lobbyText(e.text.text);
      } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_MIDDLE && sState == ST_FLY) {
        playerFlare();
      } else if (e.type == SDL_MOUSEWHEEL && sState == ST_FLY) {
        gOrbitDist = clampf(gOrbitDist - e.wheel.y * 0.1f, 0.4f, 3.f);
      } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_RIGHT) {
        gLookYaw = gLookPitch = 0;
      } else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        SDL_Keycode k = e.key.keysym.sym;
        if (k == SDLK_F11) { gSet.fullscreen = !gSet.fullscreen; SDL_SetWindowFullscreen(sWin, gSet.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); continue; }
        if (sState == ST_LOBBY) lobbyAction(lobbyKey(k));
        else if (sState == ST_MENU) menuKey(k);
        else if (sState == ST_HANGAR) hangarKey(k);
        else if (sState == ST_BRIEF) {
          if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) startFlight();
          else if (k == SDLK_ESCAPE) toMenu();
        } else if (sState == ST_DEBRIEF) {
          if (k == SDLK_RETURN || k == SDLK_KP_ENTER) toMenu();
          else if (k == SDLK_r) restartFlight();
        } else if (sState == ST_FLY) {
          if (sPauseMenu) {
            if (k == SDLK_UP) sPauseSel = (sPauseSel + 3) % 4;
            else if (k == SDLK_DOWN) sPauseSel = (sPauseSel + 1) % 4;
            else if (mpActive() && sPauseSel == 1 && (k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_RETURN)) mCraft = (mCraft + NCRAFT + (k == SDLK_LEFT ? -1 : 1)) % NCRAFT;
            else if (k == SDLK_ESCAPE || k == SDLK_p) flyKey(k, nullptr);
            else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
              if (sPauseSel == 0) flyKey(SDLK_p, nullptr);
              else if (sPauseSel == 1 && !mpActive()) { sPauseMenu = false; G.paused = false; restartFlight(); }
              else if (sPauseSel == 2) toMenu();
              else sRun = false;
            }
          } else flyKey(k, nullptr);
        }
      }
    }
    const Uint8* ks = SDL_GetKeyboardState(nullptr);
    static bool keyArr[512];
    for (int i = 0; i < 512; i++) keyArr[i] = ks[i] && !(sPauseMenu && mpActive());

    if (autoRebuild && frame == 10) { mMode = MD_MISSION; mMType = 0; rebuildWorld(true); sState = ST_BRIEF; SDL_SetRelativeMouseMode(SDL_FALSE); }
    // ---- simulate
    if (autoFire && sState == ST_FLY && playerUnit()) {
      Unit* p = playerUnit();
      Unit* t = U(G.target);
      if (!t || !t->alive) { for (auto& c : G.units) if (c.alive && c.team == T_ENEMY) { G.target = c.id; t = &c; break; } }
      if (t) {
        bool air = isAircraft(*t);
        V3 from = t->pos + V3(air ? 350.f : 550.f, air ? 30.f : 220.f, 0);
        p->pos = from; p->q = qlook(norm(t->pos + V3(0, 1.5f, 0) - from)); p->vel = V3(); p->w = V3(); p->hp = p->maxHp;
        static int n = 0; n++;
        if (n % 240 == 0) playerCycleWeapon();
        if (n % 45 == 0 && (G.weapon != W_SRAAM || G.locked)) playerFireWeapon();
        if (n % 60 == 0) { int left = 0; for (auto& c : G.units) if (c.alive && c.team == T_ENEMY) left++; printf("frame %d: targets left %d, kills %d, projectiles %zu, gun %d, lock %d\n", n, left, G.kills, G.projs.size(), p->ammo[W_GUN], G.locked); fflush(stdout); }
      }
    }
    if (autoLand && sState == ST_FLY) {
      Unit* p = playerUnit();
      if (p) {
        Base& b = G.bases[0]; V3 ax(sinf(b.yaw), 0, cosf(b.yaw));
        float along = dot(p->pos - b.pos, ax), tgtSpeed = p->agl < 15 ? 70.f : 85.f;
        float dd = -(along + 900.f);  // distance to touchdown point (runway threshold + 0)
        float gs = clampf(p->agl > 0 ? (p->agl - 5.f) / std::max(dd, 200.f) : 0.f, 0.f, 0.2f);
        (void)gs;
        float vsT = p->agl < 12.f ? -1.2f : clampf(-(p->speed * (p->agl / std::max(dd, 300.f))), -8.f, -1.f);
        if (p->onGround) { vsT = 0; }
        p->cPitch = clampf((vsT - p->vspeed) * 0.012f + (p->onGround ? -0.1f : 0.f), -0.3f, 0.3f);
        p->cThrottle = p->onGround ? 0.f : clampf(0.4f + (tgtSpeed - p->speed) * 0.05f, 0.1f, 0.9f);
        { float latx = dot(qrot(qconj(p->q), (p->pos - b.pos) - ax * along), V3(1, 0, 0)); float bk = asinf(clampf(-qright(p->q).y, -1.f, 1.f)); float bT = clampf(-latx * 0.0006f, -0.1f, 0.1f); p->cRoll = clampf((bT - bk) * 2.f, -0.5f, 0.5f); }
        p->brake = p->onGround && p->speed < 60.f;
        static float lt = -9; if (sTime - lt > 0.4f) { lt = sTime; printf("t=%5.1f spd=%5.1f agl=%6.1f vs=%5.1f along=%6.0f gnd=%d hp=%.0f thr=%.2f aoa=%.1f pit=%.1f bank=%.1f cp=%.2f cr=%.2f nz=%.1f wx=%.2f\n", sTime, p->speed, p->agl, p->vspeed, along, p->onGround, p->hp, p->throttle, p->alpha/DEG, asinf(qfwd(p->q).y)/DEG, asinf(clampf(-qright(p->q).y,-1,1))/DEG, p->cPitch, p->cRoll, p->gload, p->w.x); }
      } else { static bool once=false; if(!once){once=true;printf("PLAYER DEAD at t=%.1f\n", sTime);} }
    }
    if (autoTakeoff && sState == ST_FLY) {
      Unit* p = playerUnit();
      keyArr[SDL_SCANCODE_LSHIFT] = true;
      if (p) {
        bool heli = p->kind == K_HELI;
        float rot = heli ? 0 : (p->type == M_A10 ? 62.f : 80.f);
        if (!heli && p->agl > 40.f && p->gearPos > 0.5f) p->wantGear = false;
        if (heli && p->agl < 60.f) keyArr[SDL_SCANCODE_S] = false;
        static float lt = -9; if (sTime - lt > 2.f) { lt = sTime; printf("t=%5.1f spd=%6.1f agl=%7.1f alt=%7.1f vs=%6.1f aoa=%5.1f g=%4.1f gnd=%d thr=%.2f hp=%.0f pos=(%.0f,%.0f) pit=%.1f wx=%.2f cp=%.2f\n", sTime, p->speed, p->agl, p->pos.y, p->vspeed, p->alpha/DEG, p->gload, p->onGround, p->throttle, p->hp, p->pos.x, p->pos.z, asinf(qfwd(p->q).y)/DEG, p->w.x, p->cPitch); }
      } else { static bool once=false; if(!once){once=true;printf("PLAYER DEAD at t=%.1f\n", sTime);} }
    }
    {
      std::string why; int ev = mpPoll(why);
      if (ev == MPE_START) buildBattle();
      else if (ev == MPE_ENDED) {
        if (sState == ST_FLY) { sPauseMenu = false; rebuildWorld(false); }
        openLobby(why);
      }
    }
    static bool battle = false; if (battle != mpActive()) { battle = mpActive(); last = std::chrono::steady_clock::now(); }
    if (sState == ST_FLY) {
      if (!G.paused) {
        { Unit* pre = playerUnit(); float sp = pre ? pre->cPitch : 0, sr = pre ? pre->cRoll : 0, st = pre ? pre->cThrottle : 0; bool sb = pre ? pre->brake : false;
          if (!pre) G.scope = false;
          if (G.scope) { mdx *= 0.5f; mdy *= 0.5f; }
          updatePlayerControls(dt, keyArr, mdx, mdy);
          if (autoLand && pre) { pre->cPitch = sp; pre->cRoll = sr; pre->cThrottle = st; pre->brake = sb; } }
        if (autoTakeoff) { Unit* q = playerUnit(); if (q && q->kind != K_HELI) {
          float rot = q->type == M_A10 ? 72.f : 78.f, pit = asinf(qfwd(q->q).y) / DEG;
          float tgt = q->speed < rot ? 0.f : (q->agl < 25.f ? 9.f : 12.f);
          if (q->speed >= rot && q->agl < 3.f && pit < 12.f) q->flaps = true;
          q->cPitch = clampf((tgt - pit) * 0.15f - q->w.x * 0.3f, -0.5f, 0.6f);
        } }
        // space = no function while in flight except unused; keep neutral
        bool trigger = keyArr[SDL_SCANCODE_SPACE] || (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_LEFT));
        trigger = trigger && !(sPauseMenu && mpActive());
        if (autoBot && (mpActive() || mMode == MD_DRONES || autoBot >= 7)) trigger = testPilot(autoBot, dt);
        if (autoPower & 1) G.boostKey = true;
        if ((autoPower & 2) && !mpProtected()) if (Unit* q = playerUnit()) if (!q->shieldOn && G.energy > 60.f && G.shieldWait <= 0) playerToggleShield();
        if (autoPower) { static float lt = -9; Unit* q = playerUnit(); if (q && sTime - lt > 1.f) { lt = sTime; printf("t=%.0f energy %.0f boost %d shield %d beam %d spd %.0f mach %.2f hp %.0f kills %d target %d\n", sTime, G.energy, q->boosting, q->shieldOn, q->beamOn, q->speed, q->mach, q->hp, G.kills, G.target); fflush(stdout); } }
        updateWeapons(dt, trigger || autoFire || (autoPower & 4));
        simStep(dt);
        progressStep(dt);
        mpFrame(dt, trigger);
        Mission& M = G.mission;
        if ((M.complete || M.failed) && M.endTimer > 3.f) { sState = ST_DEBRIEF; SDL_SetRelativeMouseMode(SDL_FALSE); }
        // damage flash on crash
        if (!playerUnit() && G.respawn && G.flash < 0.01f && G.time > 0) G.flash = 0.6f;
        G.flash = std::max(0.f, G.flash - dt * 1.2f);
      }
      handleSoundEvents();
    } else if (sState != ST_FLY) {
      G.sounds.clear();
    }
    updateAudio(dt);
    // free-roam crash note
    if (sState == ST_FLY && G.respawn && G.mission.type == MT_FREE) { /* HUD tells the player to press Enter */ }

    // ---- render
    if (!sQ[0]) glGenQueries(2, sQ);
    glBeginQuery(GL_TIME_ELAPSED, sQ[sQi]);
    updateCamera(dt, sState != ST_FLY || (!playerUnit()), sTime);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    drawFrameWorld(sState != ST_FLY);
    if (sState == ST_FLY) {
      drawHUD(W, H, sTime);
      if (sMapOn) drawMap(W, H);
      if (mpActive()) drawBattleHUD(W, H, ks[SDL_SCANCODE_TAB], craftNames[mCraft]);
      if (sPauseMenu) drawPauseMenu();
      if (sHelp) drawHelp();
    } else if (sState == ST_LOBBY) lobbyDraw(W, H);
    else if (sState == ST_MENU) drawMenu();
    else if (sState == ST_HANGAR) drawHangar();
    else if (sState == ST_BRIEF) drawBrief();
    else if (sState == ST_DEBRIEF) { drawHUD(W, H, sTime); drawDebrief(); }

    glEndQuery(GL_TIME_ELAPSED);
    sQValid[sQi] = true;
    sQi ^= 1;
    if (sQValid[sQi]) {
      GLint avail = 0; glGetQueryObjectiv(sQ[sQi], GL_QUERY_RESULT_AVAILABLE, &avail);
      if (avail) { GLuint64 ns = 0; glGetQueryObjectui64v(sQ[sQi], GL_QUERY_RESULT, &ns); sGpuAvg = sGpuAvg * 0.9f + (float)(ns * 1e-6) * 0.1f; sQValid[sQi] = false; }
    }
    if (sShot && frame == sShotFrame) { screenshot(sShot, W, H); sRun = false; }
    {   // desktops slow hidden windows to about one frame a second, which would freeze a battle for everyone: do not wait for the screen then
      static bool away = false;
      bool now = mpActive() && !(SDL_GetWindowFlags(sWin) & SDL_WINDOW_INPUT_FOCUS);
      if (now != away) { away = now; SDL_GL_SetSwapInterval(!away && gSet.vsync ? 1 : 0); }
      if (away) SDL_Delay(8);
    }
    SDL_GL_SwapWindow(sWin);
    frame++;

    // dynamic resolution
    if (gSet.dynRes && sState == ST_FLY) {
      dynTimer += rawDt;
      if (dynTimer > 0.5f) {
        dynTimer = 0;
        if (sGpuAvg > 14.0f || sFrameAvg > 20.f) applyScale(sCurScale - 0.05f);
        else if (sGpuAvg < 10.0f && sFrameAvg < 18.f && sCurScale < gSet.renderScale) applyScale(std::min(gSet.renderScale, sCurScale + 0.05f));
      }
    }
    if (autoFrames && frame >= autoFrames) {
      printf("avg frame %.2f ms (%.1f fps), gpu %.2f ms, scale %.2f\n", sFrameAvg, 1000.f / sFrameAvg, sGpuAvg, sCurScale);
      sRun = false;
    }
  }
  mpLeave();
  audioShutdown();
  SDL_Quit();
  return 0;
}
