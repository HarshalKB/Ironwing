// What the player keeps between flights: credits, aircraft upgrades, and what has been found on the island
#pragma once
#include "sim.h"
enum Upgrade { UP_ENGINE, UP_WINGS, UP_ARMOR, UP_GUNS, UP_MISSILES, UP_FLARES, UP_ENERGY, UP_SCANNER, UP_COUNT };
const int UP_MAX = 3;
struct Progress {
  int credits = 0, up[UP_COUNT] = {0};
  uint32_t isle = 0, crystals = 0, places = 0; int isleTheme = 0;    // the last free-roam island and what was found there
  int totalCrystals = 0, totalPlaces = 0, missions = 0;
};
extern Progress gProg;
extern bool gProgSave;                                     // off in automatic tests
struct UpgradeInfo { const char *name, *what; };
extern const UpgradeInfo kUpgrades[UP_COUNT];
int upgradeCost(int level);                                // price of going from this level to the next
int upg(int k);                                            // level in force now: none in battles against people
int fullFlares();
void progressLoad();
void progressSave();
bool buyUpgrade(int k);
void earn(int credits, const char* why);
void progressStep(float dt);                               // pays for missions, collects crystals, discovers places

struct Crystal { V3 pos; bool got = false; };
struct Place { std::string name; V3 pos; int kind = 0, idx = 0; bool got = false; };   // kind 0 canyon, 1 cave, 2 arch, 3 peak
extern std::vector<Crystal> gCrystals;
extern std::vector<Place> gPlaces;
extern int gPaid;                                          // credits earned on this flight
void clearExplore();
void placeExplore(uint32_t seed);                          // free roam: crystals and places all over the island
void rememberIsland(uint32_t seed, int theme);
void placeHunt(uint32_t seed, int canyon, int n);          // crystal hunt mission
int crystalsLeft(V3 from, V3& nearest);
float scanRange();
void drawCrystals(V3 cam, float time);
