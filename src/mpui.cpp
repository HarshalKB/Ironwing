#include "mpui.h"
#include "gfx.h"
#include "render.h"
#include "ui.h"
#include <algorithm>
#include <cstdio>

Lobby gLobby;
const int gKillLimits[5] = {5, 10, 20, 30, 0};
const char* const gCraftNames[6] = {"F-16C Viper", "F-22 Raptor", "A-10C Warthog", "AH-64 Apache", "UH-60 Black Hawk", "X-77 Nova"};
static const uint32_t CW = RGBA(230, 238, 230), CY = RGBA(255, 220, 90), CD = RGBA(150, 168, 155), CBLUE = RGBA(120, 185, 255), CRED = RGBA(255, 115, 100);
enum { L_NAME, L_CRAFT, L_THEME, L_TOD, L_WX, L_TYPE, L_LIMIT, L_HOST, L_ADDR, L_FIXED };   // then the games found, then BACK

static int rows() { return L_FIXED + (int)mpGames().size() + 1; }
static const char* const kFile = "multiplayer.txt";
void lobbyLoad() {
  FILE* f = fopen(kFile, "r"); if (!f) return;
  char b[64];
  auto line = [&](std::string& s, size_t n) { if (!fgets(b, sizeof b, f)) return; s.clear(); for (char* c = b; *c && *c != '\n'; c++) if (*c >= 32 && *c < 127 && s.size() < n) s += *c; };
  line(gLobby.name, 14); line(gLobby.addr, 15);
  fclose(f);
}
void lobbySave() { if (FILE* f = fopen(kFile, "w")) { fprintf(f, "%s\n%s\n", gLobby.name.c_str(), gLobby.addr.c_str()); fclose(f); } }

static int change(int d) {
  Lobby& l = gLobby;
  auto cyc = [&](int& v, int n) { v = (v + n + d) % n; };
  switch (l.sel) {
    case L_CRAFT: cyc(l.craft, 6); return LB_CRAFT;
    case L_THEME: cyc(l.theme, 4); break;
    case L_TOD: cyc(l.tod, 4); break;
    case L_WX: cyc(l.wx, 4); break;
    case L_TYPE: cyc(l.teams, 2); break;
    case L_LIMIT: cyc(l.limit, 5); break;
  }
  return LB_NONE;
}
int lobbyKey(SDL_Keycode k) {
  Lobby& l = gLobby;
  if (l.connecting) return k == SDLK_ESCAPE ? LB_CANCEL : LB_NONE;
  l.sel = std::min(l.sel, rows() - 1);
  std::string* text = l.sel == L_NAME ? &l.name : (l.sel == L_ADDR ? &l.addr : nullptr);
  switch (k) {
    case SDLK_ESCAPE: return LB_BACK;
    case SDLK_UP: l.sel = (l.sel + rows() - 1) % rows(); break;
    case SDLK_DOWN: case SDLK_TAB: l.sel = (l.sel + 1) % rows(); break;
    case SDLK_LEFT: return change(-1);
    case SDLK_RIGHT: return change(1);
    case SDLK_BACKSPACE: if (text && !text->empty()) text->pop_back(); break;
    case SDLK_RETURN: case SDLK_KP_ENTER:
      if (l.sel == L_HOST) return LB_HOST;
      if (l.sel == L_ADDR) return l.addr.empty() ? LB_NONE : LB_JOIN;
      if (l.sel == rows() - 1) return LB_BACK;
      if (l.sel >= L_FIXED) { l.addr = mpGames()[l.sel - L_FIXED].addr; return LB_JOIN; }
      if (l.sel == L_NAME) { l.sel++; break; }
      return change(1);
  }
  return LB_NONE;
}
void lobbyText(const char* t) {
  Lobby& l = gLobby;
  if (l.connecting) return;
  for (; *t; t++) {
    if (l.sel == L_NAME && *t >= 32 && *t < 127 && l.name.size() < 14) l.name += *t;
    if (l.sel == L_ADDR && ((*t >= '0' && *t <= '9') || *t == '.') && l.addr.size() < 15) l.addr += *t;
  }
}

void lobbyDraw(int W, int H) {
  static const char* const themes[4] = {"Temperate", "Desert", "Arctic", "Random"};
  static const char* const tods[4] = {"Morning", "Midday", "Dusk", "Night"};
  static const char* const wxs[4] = {"Clear", "Scattered clouds", "Overcast", "Haze"};
  Lobby& l = gLobby; float u = H / 1080.f;
  l.sel = std::min(l.sel, rows() - 1);
  D2::begin(W, H);
  D2::frect(0, 0, (float)W, (float)H, RGBA(0, 0, 0, 150));
  float w = 1000 * u, x = W * 0.5f - w * 0.5f, y = 44 * u;
  D2::text(gUi, "MULTIPLAYER BATTLE", x, y, 52 * u, CW); y += 64 * u;
  D2::text(gUi, "Everyone must be on the same network (same Wi-Fi, cable or phone hotspot).", x, y, 21 * u, CD); y += 40 * u;
  bool blink = SDL_GetTicks() / 400 % 2;
  auto row = [&](int id, const char* label, const std::string& val, bool arrows) {
    bool s = l.sel == id && !l.connecting; uint32_t c = s ? CY : CW;
    if (s) D2::frect(x - 16 * u, y - 4 * u, w + 32 * u, 37 * u, RGBA(255, 220, 90, 28));
    D2::text(gUi, label, x, y, 25 * u, c);
    std::string t = val;
    if (s && arrows) t = "<  " + t + "  >"; else if (s && (id == L_NAME || id == L_ADDR)) t += blink ? "_" : " ";
    D2::text(gUi, t.c_str(), x + w, y, 25 * u, c, 2);
    y += 38 * u;
  };
  row(L_NAME, "YOUR NAME", l.name, false);
  row(L_CRAFT, "YOUR AIRCRAFT", gCraftNames[l.craft], true);
  y += 14 * u; D2::text(gUi, "START A NEW BATTLE", x, y, 20 * u, CBLUE); y += 30 * u;
  row(L_THEME, "ISLAND", themes[l.theme], true);
  row(L_TOD, "TIME OF DAY", tods[l.tod], true);
  row(L_WX, "WEATHER", wxs[l.wx], true);
  row(L_TYPE, "BATTLE TYPE", l.teams ? "Two teams" : "Everyone for themselves", true);
  row(L_LIMIT, "KILLS TO WIN", gKillLimits[l.limit] ? std::to_string(gKillLimits[l.limit]) : "No limit", true);
  row(L_HOST, "HOST THIS BATTLE  >>", "", false);
  y += 14 * u; D2::text(gUi, "JOIN A BATTLE", x, y, 20 * u, CBLUE); y += 30 * u;
  row(L_ADDR, "BY ADDRESS", l.addr, false);
  auto& g = mpGames();
  if (g.empty()) { D2::text(gUi, "Looking for battles on this network...", x, y, 23 * u, CD); y += 38 * u; }
  for (size_t i = 0; i < g.size(); i++) {
    if (y > H - 190 * u) break;
    char b[128]; snprintf(b, sizeof b, "%s   %d player%s   %s%s", g[i].map.c_str(), g[i].players, g[i].players == 1 ? "" : "s", g[i].teams ? "teams" : "free for all", g[i].sameVersion ? "" : "   DIFFERENT VERSION");
    row(L_FIXED + (int)i, (g[i].name + "'s battle").c_str(), b, false);
  }
  row(rows() - 1, "BACK", "", false);
  if (!l.status.empty()) drawWrapped(l.status, x, H - 122 * u, w, 23 * u, l.connecting ? CY : CRED);
  D2::text(gUi, l.connecting ? "Esc cancel" : "Up/Down select   Left/Right change   Enter confirm   Esc back", x, H - 48 * u, 20 * u, CD);
  D2::flush();
}

static uint32_t teamCol(int t) { return t == 1 ? CBLUE : (t == 2 ? CRED : CW); }
static void scoreboard(int W, int H, float u) {
  const MpPlayer* p = mpPlayers(); std::vector<int> o;
  for (int i = 0; i < MP_MAX; i++) if (p[i].used) o.push_back(i);
  bool teams = mpConfig().teams;
  std::sort(o.begin(), o.end(), [&](int a, int b) { if (teams && p[a].team != p[b].team) return p[a].team < p[b].team; return p[a].kills != p[b].kills ? p[a].kills > p[b].kills : (p[a].deaths != p[b].deaths ? p[a].deaths < p[b].deaths : a < b); });
  float w = 860 * u, h = (150 + 36 * o.size()) * u, x = W * 0.5f - w * 0.5f, y = 130 * u;
  D2::frect(x, y, w, h, RGBA(6, 12, 16, 215)); D2::rect(x, y, w, h, 2 * u, RGBA(120, 185, 255, 150));
  x += 30 * u; y += 18 * u;
  if (teams) {
    int k[3] = {0, 0, 0}; for (int i : o) k[p[i].team % 3] += p[i].kills;
    D2::textf(gUi, x, y, 28 * u, CBLUE, 0, "BLUE %d", k[1]); D2::textf(gUi, x + 170 * u, y, 28 * u, CRED, 0, "RED %d", k[2]);
  } else D2::text(gUi, "SCORES", x, y, 28 * u, CW);
  if (mpConfig().killLimit) D2::textf(gUi, x + w - 60 * u, y + 4 * u, 20 * u, CD, 2, "first to %d", mpConfig().killLimit);
  y += 46 * u;
  auto cols = [&](const char* a, const char* b, const char* c, const char* d, const char* e, uint32_t col, float s) {
    D2::text(gUi, a, x, y, s, col); D2::text(gUi, b, x + 270 * u, y, s, col);
    D2::text(gUi, c, x + 590 * u, y, s, col, 2); D2::text(gUi, d, x + 690 * u, y, s, col, 2); D2::text(gUi, e, x + w - 60 * u, y, s, col, 2);
  };
  cols("PILOT", "AIRCRAFT", "KILLS", "LOST", "DELAY", CD, 18 * u); y += 32 * u;
  for (int i : o) {
    if (i == mpMe()) D2::frect(x - 12 * u, y - 3 * u, w - 36 * u, 33 * u, RGBA(255, 220, 90, 30));
    const char* cn = "-"; const int ids[6] = {M_F16, M_F22, M_A10, M_AH64, M_UH60, M_NOVA}; for (int k = 0; k < 6; k++) if (ids[k] == p[i].craft) cn = gCraftNames[k];
    char a[8], b[8], c[16]; snprintf(a, 8, "%d", p[i].kills); snprintf(b, 8, "%d", p[i].deaths);
    if (i == 0) snprintf(c, 16, "host"); else snprintf(c, 16, "%d ms", p[i].ping);
    cols(p[i].name.c_str(), cn, a, b, c, teams ? teamCol(p[i].team) : CW, 23 * u); y += 36 * u;
  }
  if (mpHosting()) { std::string a = mpLocalAddress(); if (!a.empty()) D2::textf(gUi, W * 0.5f, y + 8 * u, 19 * u, CD, 1, "Others can join from the list, or by address: %s", a.c_str()); }
}

void drawMissileWarning(int W, int H, int flares) {
  float u = H / 1080.f;
  float md, mb;
  if (mpMissileWarning(&md, &mb)) {
    float a = fabsf(mb), cx = W * 0.5f, cy = H * 0.5f, R = H * 0.3f;
    const char* from = a < 0.6f ? "AHEAD" : (a > 2.5f ? "BEHIND" : (mb > 0 ? "THE RIGHT" : "THE LEFT"));
    uint32_t c = SDL_GetTicks() / 140 % 2 ? CRED : RGBA(255, 255, 255);
    D2::frect(cx - 330 * u, H * 0.28f, 660 * u, 84 * u, RGBA(90, 0, 0, 170));
    D2::textf(gUi, cx, H * 0.28f + 6 * u, 38 * u, c, 1, "MISSILE FROM %s  %.1f km", from, md / 1000.f);
    D2::text(gUi, flares ? "Press U for flares and turn hard" : "No flares left - turn hard", cx, H * 0.28f + 52 * u, 22 * u, RGBA(255, 255, 255), 1);
    float dx = sinf(mb), dy = -cosf(mb), x = cx + dx * R, y = cy + dy * R;   // arrow towards it, nose at the top
    D2::tri(x + dx * 26 * u, y + dy * 26 * u, x - dx * 14 * u - dy * 20 * u, y - dy * 14 * u + dx * 20 * u, x - dx * 14 * u + dy * 20 * u, y - dy * 14 * u - dx * 20 * u, c);
  }
}

void drawBattleHUD(int W, int H, bool scores, const char* nextCraft) {
  float u = H / 1080.f; const MpPlayer* p = mpPlayers(); int me = mpMe();
  D2::begin(W, H);
  Unit* pl = playerUnit();
  if (pl && G.hudOn) {   // teammates' names (enemies are marked by the weapons display)
    float x, y;
    for (int i = 0; i < MP_MAX; i++) {
      if (!p[i].used || i == me || !p[i].alive) continue;
      Unit* t = U(p[i].unit); if (!t || t->team == T_ENEMY || dist(t->pos, pl->pos) > 15000.f || !projectToScreen(t->pos, x, y, W, H)) continue;
      D2::circle(x, y, 9 * u, 2 * u, CBLUE, 20); D2::text(gHud, p[i].name.c_str(), x, y + 12 * u, 17 * u, CBLUE, 1);
    }
    float sx = 30 * u, sy = H * 0.5f - 60 * u;
    D2::textf(gHud, sx, sy, 22 * u, CW, 0, "KILLS %d   LOST %d", p[me].kills, p[me].deaths);
    D2::textf(gHud, sx, sy + 28 * u, 20 * u, mpFlares() ? CD : CRED, 0, "FLARES %d (U)", mpFlares());
    D2::text(gHud, "Tab: scores", sx, sy + 54 * u, 18 * u, CD);
  }
  int n = 0; for (int i = 0; i < MP_MAX; i++) n += p[i].used;
  if (n == 1) {
    std::string a = mpLocalAddress();
    D2::textf(gUi, W * 0.5f, 96 * u, 23 * u, CY, 1, a.empty() ? "Waiting for players" : "Waiting for players - this computer's address: %s", a.c_str());
  }
  if (pl && mpProtected()) D2::text(gUi, pl->onGround ? "SAFE ON THE GROUND" : (mpParked() ? "SAFE - climb away" : "SAFE FOR A MOMENT - ends when you shoot"), W * 0.5f, H * 0.2f + 40 * u, 22 * u, CBLUE, 1);
  drawMissileWarning(W, H, mpFlares());
  if (!pl) {
    D2::text(gUi, "SHOT DOWN", W * 0.5f, H * 0.62f, 50 * u, CRED, 1);
    if (mpRespawnWait() > 0) D2::textf(gUi, W * 0.5f, H * 0.62f + 64 * u, 26 * u, CW, 1, "Back in %d", (int)ceilf(mpRespawnWait()));
    else D2::textf(gUi, W * 0.5f, H * 0.62f + 64 * u, 26 * u, CW, 1, "ENTER to fly again     Left/Right change aircraft:  %s", nextCraft);
  }
  if (const char* b = mpBanner()) D2::text(gUi, b, W * 0.5f, 60 * u, 50 * u, CY, 1);
  if (scores || mpBanner() || !pl) scoreboard(W, H, u);
  D2::flush();
}
