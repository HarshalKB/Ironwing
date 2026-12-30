// Battles over the local network. One player hosts and relays; everybody simulates their own aircraft and shots.
#pragma once
#include "sim.h"
#include <string>
#include <vector>

const int MP_MAX = 12;               // players in one battle
const int MP_PORT = 47800;           // UDP

struct MpConfig {
  uint32_t seed = 1; int theme = 0;                                            // which island
  int tod = 1, wx = 0;
  bool teams = false; int killLimit = 10;                                      // 0: endless
};
struct MpPlayer {
  bool used = false; std::string name; int team = 0, craft = 0, kills = 0, deaths = 0, ping = 0;
  int unit = -1; bool alive = false;                                           // unit: index in G.units
};
struct MpGame { std::string name, addr, map; int players = 0; bool teams = false, sameVersion = true; uint32_t seen = 0; };

// lobby
void mpSearch(bool on);                                    // look for games on this network
const std::vector<MpGame>& mpGames();
bool mpHost(const MpConfig& c, const std::string& name, int craft, std::string& err);
bool mpJoin(const std::string& addr, const std::string& name, int craft, std::string& err);
std::string mpLocalAddress();                              // this computer's address on the network, for friends to type in
void mpLeave();

// running
enum { MPE_NONE, MPE_START, MPE_ENDED };                   // START: build mpConfig()'s world, then call mpWorldReady()
int mpPoll(std::string& why);                              // once per frame in every state
void mpWorldReady();
bool mpActive();                                           // connected or hosting, with the world built
bool mpBusy();                                             // any session, including one still connecting
bool mpHosting();
const MpConfig& mpConfig();
const MpPlayer* mpPlayers();                               // MP_MAX entries
int mpMe();
int mpPlayerOf(int unit);                                  // player index flying this unit, or -1
void mpFrame(float dt, bool trigger);                      // after simStep
void mpSpawn(int craft);                                   // put this player on the ground at their airbase
float mpRespawnWait();                                     // seconds until allowed
bool mpParked();                                           // at the start position, not yet taken off
bool mpProtected();                                        // parked or just taken off: cannot be hurt
const char* mpBanner();                                    // round result while it is being shown, or null
bool mpMissileWarning(float* metres = nullptr, float* bearing = nullptr);   // nearest homing missile after this player; bearing: radians right of the nose
bool mpUnitSafe(int unit);                                 // another player who cannot be hurt right now
void mpPlayerFlare();
int mpFlares();

// called by the simulation
void mpFired(Proj& p);                                     // this player launched something: number it and tell everyone
void mpHitUnit(int unit, float dmg);                       // this player's weapon hit another player's aircraft
void mpPlayerDied();
