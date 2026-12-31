// Game simulation: units, flight dynamics, weapons, AI, particles, missions
#pragma once
#include "m3d.h"
#include "world.h"
#include "models.h"
#include <vector>
#include <string>

enum Team { T_FRIEND = 0, T_ENEMY = 1, T_NEUTRAL = 2 };
enum UKind { K_JET, K_HELI, K_TRANSPORT, K_TANK, K_TRUCK, K_APC, K_SAM, K_RADAR, K_AAA, K_STRUCT, K_SHIP, K_PILOT, K_DECOR };
enum WType { W_GUN, W_SRAAM, W_MRAAM, W_AGM, W_BOMB, W_ROCKET, W_COUNT };
enum AIMode {
  AI_NONE, AI_PLAYER, AI_PATROL, AI_ENGAGE, AI_ESCORT, AI_ROUTE, AI_RTB, AI_GROUND_IDLE, AI_GROUND_PATROL, AI_HOVER_ATTACK, AI_STATIC, AI_NET, AI_RUNNER   // AI_NET: another player, moved by mp.cpp
};

struct AeroDef {
  float mass, fuel, S, b, CL0, CLa, alphaStall, CD0, k, CYb;
  float thrustMil, thrustAB, machCrit, waveCD;
  float Ix, Iy, Iz;
  float pitchAcc, rollAcc, yawAcc;      // max control angular accelerations (rad/s^2)
  float rollRate, yawRate, gMax, gMin, alphaLim;
  float burnMil, burnAB;
  float gearCD, flapCL, flapCD, brakeCD;
  float qAuth;
};
struct HeliDef {
  float mass, fuel, rotorR, thrustMax, hoverColl, tiltMax, tiltMin;
  float yawRate, cdaF, cdaS, cdaV, burn;
};

struct UnitDef {
  const char* name;
  UKind kind;
  float hp, radius, speed;       // speed: cruise (AI) / ground speed
  int ammo[W_COUNT];             // gun rounds, then store counts
  int flares;
  float gunDmg, gunRate;
  bool playable;
  const char* role;
};
extern UnitDef gDefs[M_COUNT];
const AeroDef& aeroFor(int type);
const HeliDef& heliFor(int type);
float approachSpeed(int type);   // recommended final approach speed, m/s
void initDefs();

struct Unit {
  int id = -1, type = 0;
  UKind kind = K_DECOR;
  Team team = T_NEUTRAL;
  bool alive = false, wreck = false, visible = true;
  V3 pos, vel;
  Q q;
  V3 w;                 // body angular velocity (x pitch-up, y yaw-left, z roll-left)
  float hp = 100, maxHp = 100, radius = 5;
  // controls
  float cPitch = 0, cRoll = 0, cYaw = 0, cThrottle = 0.6f, cColl = 0.6f;
  float throttle = 0.6f, coll = 0.6f;
  bool wantGear = true, brake = false, flaps = false, assist = true;
  float gearPos = 1, brakePos = 0;
  float gearHit = 0;    // hardest recent wheel impact already charged as damage (m/s)
  bool wantLift = false;  // landing thrusters (jets) selected
  float liftPos = 0;    // thruster spool 0..1
  bool parked = false;  // parking brake, set by a thruster landing, released by throttle
  float liftIdle = 0;   // seconds sitting on the ground with thrusters running
  bool flown = false;   // has been airborne since the last full stop
  // derived state
  float speed = 0, mach = 0, alpha = 0, beta = 0, gload = 1, agl = 0, fuel = 0, ab = 0, rho = 1.2f, vspeed = 0;
  bool onGround = false, stalled = false;
  float gTunnel = 0;
  float rotorAng = 0, rotorSpd = 1, tailAng = 0;
  Anim anim;
  // weapons
  int ammo[W_COUNT] = {0};
  int flares = 0, chaff = 0;
  float gunCool = 0, msCool = 0, flareCool = 0;
  // AI
  AIMode ai = AI_NONE;
  int target = -1, tag = -1;
  float aiTimer = 0, fireTimer = 0, evadeTimer = 0, skill = 0.5f;
  std::vector<V3> route;
  int wp = 0;
  int leader = -1;       // follow target (wingman / escort)
  V3 home;
  // ground
  float turret = 0, turretTgt = 0, gunElev = 0, dish = 0;
  float reload = 0;
  float radarLock = 0;   // SAM: time tracking
  int salvos = 0;
  // visuals / damage
  float smokeT = 0, fireT = 0, deathT = 0, hitFlash = 0;
  float damageVis = 0;
  float engineGlow = 0;
  bool isPlayer = false;
  char name[24] = {0};
  float loiterT = 0;
  float captureT = 0;    // for rescue/transfer objective timers
  float spawnDelay = 0;
  // X-77 Nova powers (the player's energy is in Game)
  bool shieldOn = false, boosting = false, beamOn = false;
  float boostVis = 0, shieldVis = 0, shieldHit = 0;       // smoothed for drawing
  V3 beamEnd;
  bool sharpOn = false;  // sharp turn: side thrusters swing the aircraft round
  float sharp = 0, sharpVis = 0, sharpVs = 0, sharpVa = 0;                          // wanted direction (-1 left, 1 right), and smoothed
  uint32_t netT = 0;     // time stamp of the network state being shown
};

enum PKind { PK_BULLET, PK_MISSILE, PK_BOMB, PK_ROCKET, PK_SHELL, PK_FLAK };
struct Proj {
  bool alive = false;
  PKind kind = PK_BULLET;
  WType wt = W_GUN;
  V3 pos, vel, prev;
  Q q;
  int owner = -1, target = -1;
  Team team = T_NEUTRAL;
  float age = 0, life = 3, dmg = 10, blast = 0, burn = 0, maxG = 20, fov = 0.5f;
  int guidance = 0;      // 0 none, 1 IR, 2 radar, 3 SAM radar, 4 ground seeker
  bool tracer = false;
  bool flareLured = false;
  V3 aim;                // last known target pos
  float trail = 0;
  bool remote = false;   // another player's shot: shown here, but hits are decided on their computer
  bool hostile = false;  // a drone's shot: can only hit the player
  uint32_t netId = 0; int shooter = -1;
};

struct Particle {
  V3 pos, vel;
  float size = 1, grow = 0, life = 1, maxLife = 1, drag = 0, grav = 0;
  float c0[4], c1[4];
  uint8_t type = 0;      // 0 smoke (alpha), 1 glow (additive)
  bool alive = false;
};

struct Objective {
  std::string text;
  int type = 0;          // see missions.cpp
  int status = 0;        // 0 active, 1 done, 2 failed
  bool optional = false, hidden = false;
  V3 pos;
  float radius = 0, progress = 0, timer = 0;
  std::vector<int> units;
  int count = 0, need = 0;
};

enum MissionType { MT_FREE, MT_INTERCEPT, MT_STRIKE, MT_CAS, MT_ESCORT, MT_RECON, MT_RESCUE, MT_DEFEND, MT_INSERT, MT_DRONES, MT_CHASE, MT_NEST, MT_HUNT, MT_CANRESCUE, MT_COUNT };

struct Mission {
  int type = MT_FREE;
  std::string title, brief, callsign;
  std::vector<Objective> obj;
  float timeLimit = 0, elapsed = 0;
  int difficulty = 1;
  bool complete = false, failed = false;
  std::string failReason;
  uint32_t seed = 0;
  float endTimer = 0;
  int bonusRTB = 0;
};

struct Base {
  V3 pos;                // runway centre
  float yaw = 0;         // runway heading (direction of +runway axis)
  float length = 1800, width = 45;
  Team team = T_FRIEND;
  std::string name;
  bool hasRunway = true;
  V3 helipad;
  float groundY = 0;
};

// Guidance to one end of a runway, on a 3 degree glide path (angles in radians)
struct Approach {
  V3 dir;                // landing direction
  V3 aim;                // touchdown aim point on the runway
  float dist = 0;        // along-track distance to the aim point (m, negative once past it)
  float loc = 0;         // > 0: aircraft is right of the centreline
  float gs = 0;          // > 0: aircraft is above the glide path
  bool active = false;   // in the approach cone and heading for the runway
  bool terrain = false;  // hills poke through the glide path
};
const float kGlide = 3.f * DEG;

struct Msg { std::string text; float t; uint32_t col; };

struct SoundEvt { int type; V3 pos; float vol; };

struct Settings {
  int quality = 2;            // 0..3
  float renderScale = 0.85f;
  bool dynRes = true;
  bool vsync = true;
  bool fullscreen = false;
  float mouseSens = 1.0f;
  bool mouseFlight = true;
  bool invertY = false;
  bool assist = true;
  int difficulty = 1;         // 0 easy 1 normal 2 hard
  bool metric = false;
  float volume = 0.6f;
  bool bloom = true;
  int fpsCap = 0;
};
extern Settings gSet;

struct Game {
  std::vector<Unit> units;
  std::vector<Proj> projs;
  std::vector<Particle> parts;
  std::vector<Base> bases;
  std::vector<Msg> msgs;
  std::vector<SoundEvt> sounds;
  Mission mission;
  int player = -1;
  int craft = M_F16;
  double time = 0;
  int kills = 0, groundKills = 0, shotsFired = 0, shotsHit = 0, deaths = 0, score = 0;
  float shake = 0, flash = 0, hurt = 0;
  bool paused = false;
  // player weapon/target state
  int weapon = 1;
  int target = -1;
  float lockT = 0;
  bool locked = false;
  float energy = 100, energyWait = 0, shieldWait = 0, laserT = 0;   // X-77 Nova: 0..100; seconds until recharging, until the shield can return
  bool boostKey = false;
  bool scope = false;       // zoomed aiming view
  bool chaseOff = false;    // Tab does not work here: a cave or arch is close
  bool chasing = false;     // Tab held: the aircraft is turning toward the target by itself
  int wave = 0; float waveT = -1;   // drone attack: waves started so far, seconds to the next one (negative while fighting)
  int flares = 10; float flareCool = 0;
  float tipT = 0;           // seconds the player has been lying upside down or on a side
  float mslWarn = 0;        // incoming missile warning
  V3 mslDir;
  float rwrT = 0;           // radar illuminated
  float stickX = 0, stickY = 0;
  int view = 0;
  bool autopilot = false;
  float apAlt = 0, apHdg = 0, apSpd = 0;
  bool hudOn = true;
  float camShakeT = 0;
  int partCursor = 0;
  bool resupplied = false;
  float resupplyT = 0;
  int nextWp = 0;
  int navMode = 0;          // airport guidance: 0 auto, 1..n a fixed base, -1 off
  bool respawn = false;
  float missionStartMsg = 0;
  // static scenery batches
  struct Decor { Mesh mesh; V3 center; float radius; };
  std::vector<Decor> decor;
};
extern Game G;

// --- simulation API
void initGameWorld();
int spawnUnit(int type, Team team, V3 pos, float yawRad, AIMode ai = AI_NONE, bool airborne = false);
Unit* U(int id);
void simStep(float dt);
void damageUnit(int id, float dmg, int attacker, bool crash = false);   // crash: hitting the ground or water, which no shield stops
void killUnit(int id, int attacker);
void explode(V3 pos, float radius, float dmg, int owner, Team team, float size = 1.f);
void addMsg(const std::string& s, uint32_t col = 0xFFFFFFFFu);
void playSound(int type, V3 pos, float vol = 1.f);
void spawnParticle(V3 pos, V3 vel, float size, float grow, float life, const float* c0, const float* c1, uint8_t type, float drag = 0, float grav = 0);
void smokePuff(V3 pos, V3 vel, float size, float life, float dark = 0.3f, float alpha = 0.5f);
void fireGlow(V3 pos, V3 vel, float size, float life);
bool playerFireGun();
bool playerFireWeapon();
void playerCycleWeapon();
void playerCycleTarget(bool nearest);
int fullAmmo(int type, int w);            // what an aircraft carries in this mode
void playerFlare();
void flareBurst(const Unit& u);           // the burning flares, for show
bool dronesOut();                              // a mission with armed drones: flares, health bar, many missiles
void stepRunner(Unit& u, float dt);            // the courier in a canyon chase
int spawnRunner(int canyon);
void startNest(uint32_t seed);
bool updateNest(struct Objective& o, float dt); // true once every generator is gone
void warGlow(V3 pos, float size, float life);   // red light of a drone's shot
// drones.cpp
bool isDrone(const Unit& u);
int droneWaves();
void startDrones(uint32_t seed);
bool updateWaves(Objective& o, float dt);
void stepDrone(Unit& u, float dt);
bool hasPowers(int type);                 // laser, shield and boost instead of a cannon
void playerToggleShield();
int laserTrace(const Unit& from, bool remote, V3& end);   // unit hit or -1, and where the beam stops
void energyGlow(V3 pos, V3 vel, float size, float life);
void initWeapons();
void updateWeapons(float dt, bool trigger);
const char* weaponName(int w);
void playerToggleGear();
void playerToggleThrusters();
void updatePlayerControls(float dt, const bool* keys, float mdx, float mdy);
Unit* playerUnit();
float terrainAGL(V3 p);
V3 unitForward(const Unit& u);
bool isAircraft(const Unit& u);
bool isGround(const Unit& u);
bool isTargetable(const Unit& u);
V3 unitVelocityAim(const Unit& u);
float groundHeightAt(float x, float z);
int navBase();                                   // base being guided to, or -1
void playerCycleNav();
Approach runwayApproach(const Unit& u, const Base& b);

// flight
void stepFlight(Unit& u, float dt);
void aiSteerPlane(Unit& u, V3 dir, float wantSpeed, float aggr, float dt);
void aiSteerHeli(Unit& u, V3 wantPos, float wantYaw, float maxSpd, float dt);
V3 gunAim(const Unit& u, const Unit& t);                                  // where to point the nose so shots meet the target
void chaseSteer(Unit& u, const Unit& t, float strength, float dt, float clear = 0.f);      // fly the aircraft onto a target
void autopilotStep(Unit& u, float alt, float hdg, float spd, float dt);
float airDensity(float h);
float speedOfSound(float h);
V3 bulletLead(const Unit& shooter, const Unit& tgt, float bulletSpeed);
bool computeBombImpact(const Unit& u, V3& impact, float* tof);

// missions
void generateMission(int type, uint32_t seed, int craft, int tod, int wx, int theme);
void startFreeRoam(uint32_t seed, int craft, int tod, int wx, int theme, bool hostile);
void updateMission(float dt);
const char* missionTypeName(int t);
const char* missionTypeBlurb(int t);
void placePlayer(bool onRunway);
void buildDecorFromBases();
void clearGame();
bool playerTipped();                 // stuck on its back or side on the ground, but not destroyed
void playerFlipUpright();            // put it back on its wheels where it is
int spawnParked(int type, const Base& b, float along, float sideways);
void startBattleWorld(uint32_t seed, int craft, int tod, int wx, int theme);   // island without targets or traffic

bool atBase(const Base& b, V3 p);                // on or beside the airport
