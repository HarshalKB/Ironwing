// Multiplayer screens: lobby, scoreboard and in-battle notices
#pragma once
#include "mp.h"
#include <SDL.h>

struct Lobby {
  std::string name = "Pilot", addr, status;
  int craft = 0, tod = 1, wx = 1, theme = 0, teams = 0, limit = 1;
  int sel = 0; bool connecting = false;
};
extern Lobby gLobby;
extern const int gKillLimits[5];
extern const char* const gCraftNames[6];
void drawMissileWarning(int W, int H, int flares);        // between D2::begin and flush

enum { LB_NONE, LB_BACK, LB_HOST, LB_JOIN, LB_CRAFT, LB_CANCEL };
void lobbyLoad();                                          // remembered name and address
void lobbySave();
int lobbyKey(SDL_Keycode k);
void lobbyText(const char* t);
void lobbyDraw(int W, int H);

void drawBattleHUD(int W, int H, bool scores, const char* nextCraft);
