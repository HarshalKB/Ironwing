#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#undef near
#undef far
#else
#include <arpa/inet.h>
#include <cerrno>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include "mp.h"
#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <deque>
#include <random>

// ---------------------------------------------------------------- Windows and Linux networking
#ifdef _WIN32
static void netStart() { static bool done = false; if (!done) { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); done = true; } }
static int netSocket() { netStart(); SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); if (s == INVALID_SOCKET) return -1; u_long on = 1; ioctlsocket(s, FIONBIO, &on); return (int)s; }
static void netClose(int s) { closesocket((SOCKET)s); }
static bool netInUse() { int e = WSAGetLastError(); return e == WSAEADDRINUSE || e == WSAEACCES; }
static bool netSkip() { int e = WSAGetLastError(); return e == WSAECONNRESET || e == WSAENETRESET || e == WSAEMSGSIZE; }   // one packet failed, more may follow
#else
static int netSocket() { return socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); }
static void netClose(int s) { close(s); }
static bool netInUse() { return errno == EADDRINUSE; }
static bool netSkip() { return errno == EINTR || errno == ECONNREFUSED; }
#endif

// ---------------------------------------------------------------- bytes
static const uint32_t MAGIC = 0x474E5749;                  // "IWNG"
static const uint8_t VERSION = 5;                          // raise when packets, the world generator or the way aircraft fly change
enum PType : uint8_t { P_QUERY = 1, P_GAME, P_JOIN, P_WELCOME, P_REFUSE, P_DATA, P_BYE };
enum EType : uint8_t { E_FIRE = 1, E_FLARE, E_HIT, E_DEATH, E_ROSTER, E_WIN, E_CRAFT };

struct Out {
  std::vector<uint8_t> b;
  void raw(const void* p, size_t n) { const uint8_t* c = (const uint8_t*)p; b.insert(b.end(), c, c + n); }
  template <class T> void v(T x) { raw(&x, sizeof x); }
  void s(const std::string& t) { size_t n = std::min<size_t>(t.size(), 40); v<uint8_t>((uint8_t)n); raw(t.data(), n); }
  void v3(V3 a) { v(a.x); v(a.y); v(a.z); }
};
// Everything read here came from another computer: reads past the end and non-numbers mark the packet bad.
struct In {
  const uint8_t* p; size_t n; bool ok = true;
  void raw(void* d, size_t k) { if (k > n) { ok = false; memset(d, 0, k); n = 0; return; } memcpy(d, p, k); p += k; n -= k; }
  template <class T> T v() { T x; raw(&x, sizeof x); return x; }
  float f(float lim = 1e6f) { float x = v<float>(); if (!(fabsf(x) <= lim)) { ok = false; return 0; } return x; }
  double d(double lim) { double x = v<double>(); if (!(fabs(x) <= lim)) { ok = false; return 0; } return x; }
  V3 v3(float lim) { float a = f(lim), b = f(lim), c = f(lim); return V3(a, b, c); }
  std::string s() {
    size_t k = v<uint8_t>(); if (k > 40 || k > n) { ok = false; return ""; }
    std::string t; for (size_t i = 0; i < k; i++) { char c = (char)p[i]; t += c >= 32 && c < 127 ? c : '?'; }
    p += k; n -= k; return t;
  }
};
static Out head(PType t) { Out o; o.v(MAGIC); o.v(VERSION); o.v<uint8_t>(t); return o; }

// ---------------------------------------------------------------- state
struct NetState {
  uint32_t t = 0; V3 at; V3 vel; Q q; V3 w;
  uint8_t flags = 0, throttle = 0, hp = 0, ab = 0;
};
enum { F_ALIVE = 1, F_GUN = 2, F_GEAR = 4, F_SAFE = 8, F_GROUND = 16, F_SHIELD = 32, F_BOOST = 64 };

struct Channel {                                           // ordered events that must arrive, resent until acknowledged
  uint32_t outSeq = 0, inSeq = 0;
  std::deque<std::pair<uint32_t, std::vector<uint8_t>>> out;
  void push(const Out& o) { out.push_back({++outSeq, o.b}); }
  void acked(uint32_t a) { while (!out.empty() && (int32_t)(out.front().first - a) <= 0) out.pop_front(); }
};
struct Peer {                                              // on the host: one per remote player; on a client: peer 0 is the host
  sockaddr_in addr{}; uint32_t token = 0; Channel ch; uint32_t heard = 0, echo = 0; bool ready = false; int burst = 0;
};
struct Remote { NetState s; bool have = false; double offset = 0; V3 err; Q shown; float gun = 0; uint32_t seen = 0; };

static int sSock = -1; static bool sHosting = false, sWorld = false, sSearching = false;
static uint32_t sJoinSince = 0, sJoinSent = 0, sToken = 0; static bool sJoining = false; static sockaddr_in sHostAddr{};
static MpConfig sCfg; static MpPlayer sPl[MP_MAX]; static Peer sPeer[MP_MAX]; static Remote sRem[MP_MAX];
static NetState sMine; static int sMe = 0; static std::string sMyName; static int sMyCraft = M_F16;
static std::vector<MpGame> sGames; static uint32_t sQuerySent = 0;
static float sSafe = 0, sWait = 0, sFlareCool = 0, sBannerT = 0; static int sFlares = 0, sLastHitBy = -1; static float sLastHitAge = 99;
static uint32_t sWorldSum = 0, sShot = 0; static bool sNewRound = false, sParked = false;
static const float kSafeAir = 10.f;                         // seconds without harm after taking off from a new start
 static std::string sBanner; static uint32_t sRosterAt = 0;

static uint32_t now() { return SDL_GetTicks(); }
static uint32_t rnd() { static std::random_device rd; return rd(); }
bool mpBusy() { return sHosting || sJoining || sSock >= 0 ? (sHosting || sJoining || sWorld || sToken) : false; }
bool mpActive() { return sWorld; }
bool mpHosting() { return sHosting; }
const MpConfig& mpConfig() { return sCfg; }
const MpPlayer* mpPlayers() { return sPl; }
int mpMe() { return sMe; }
const std::vector<MpGame>& mpGames() { return sGames; }
float mpRespawnWait() { return sWait; }
bool mpParked() { return sWorld && sParked; }
bool mpProtected() { return sWorld && sSafe > 0; }
int mpFlares() { return sFlares; }
const char* mpBanner() { return sWorld && sBannerT > 0 ? sBanner.c_str() : nullptr; }
int mpPlayerOf(int unit) { if (sWorld && unit >= 0) for (int i = 0; i < MP_MAX; i++) if (sPl[i].used && i != sMe && sPl[i].unit == unit) return i; return -1; }

// ---------------------------------------------------------------- sockets
static bool sameAddr(const sockaddr_in& a, const sockaddr_in& b) { return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port; }
static bool isLocal(const sockaddr_in& a) {                // only ever talk to private network addresses
  uint32_t h = ntohl(a.sin_addr.s_addr);
  return (h >> 24) == 10 || (h >> 24) == 127 || (h >> 20) == 0xAC1 || (h >> 16) == 0xC0A8 || (h >> 16) == 0xA9FE;
}
static std::string addrText(const sockaddr_in& a) { char b[32] = ""; inet_ntop(AF_INET, &a.sin_addr, b, sizeof b); return b; }
static void sendTo(const Out& o, const sockaddr_in& a) { if (sSock >= 0) sendto(sSock, (const char*)o.b.data(), o.b.size(), 0, (const sockaddr*)&a, sizeof a); }
static bool openSock(int port, std::string& err) {
  if (sSock >= 0) { netClose(sSock); sSock = -1; }
  sSock = netSocket();
  if (sSock < 0) { err = "No network available"; return false; }
  int on = 1; setsockopt(sSock, SOL_SOCKET, SO_BROADCAST, (const char*)&on, sizeof on);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = INADDR_ANY;
  if (bind(sSock, (sockaddr*)&a, sizeof a)) {
    err = netInUse() ? "This computer is already hosting a battle" : "Could not open the network port";
    netClose(sSock); sSock = -1; return false;
  }
  return true;
}
struct Net { std::string name; sockaddr_in addr{}, bcast{}; bool virt = false; };
static std::vector<Net> nets() {                           // every private IPv4 network this computer is on
  std::vector<Net> v;
#ifdef _WIN32
  netStart();
  ULONG size = 32768; std::vector<uint8_t> buf(size);
  ULONG fl = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
  ULONG r = GetAdaptersAddresses(AF_INET, fl, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &size);
  if (r == ERROR_BUFFER_OVERFLOW) { buf.resize(size); r = GetAdaptersAddresses(AF_INET, fl, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &size); }
  if (r != NO_ERROR) return v;
  for (auto* a = (IP_ADAPTER_ADDRESSES*)buf.data(); a; a = a->Next) {
    if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
    for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
      if (u->Address.lpSockaddr->sa_family != AF_INET) continue;
      Net n; n.addr = n.bcast = *(sockaddr_in*)u->Address.lpSockaddr;
      uint32_t mask = u->OnLinkPrefixLength ? 0xFFFFFFFFu << (32 - std::min<int>(u->OnLinkPrefixLength, 32)) : 0;
      n.bcast.sin_addr.s_addr |= ~htonl(mask);
      std::wstring d = a->Description; n.virt = d.find(L"Virtual") != std::wstring::npos || d.find(L"VPN") != std::wstring::npos;
      if (isLocal(n.addr)) v.push_back(n);
    }
  }
#else
  ifaddrs* l = nullptr; if (getifaddrs(&l)) return v;
  for (ifaddrs* i = l; i; i = i->ifa_next) {
    if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_RUNNING) || !(i->ifa_flags & IFF_BROADCAST) || !i->ifa_broadaddr) continue;
    Net n; n.name = i->ifa_name; n.addr = *(sockaddr_in*)i->ifa_addr; n.bcast = *(sockaddr_in*)i->ifa_broadaddr;
    for (const char* p : {"docker", "br-", "veth", "virbr"}) if (n.name.compare(0, strlen(p), p) == 0) n.virt = true;
    if (isLocal(n.addr)) v.push_back(n);
  }
  freeifaddrs(l);
#endif
  return v;
}
std::string mpLocalAddress() {
  static std::string best; static uint32_t at = 0;         // asked for every frame while waiting: look again every few seconds
  if (at && now() - at < 3000) return best;
  at = now() | 1; best.clear(); bool virt = true;
  for (auto& n : nets()) if (best.empty() || (virt && !n.virt)) { best = addrText(n.addr); virt = n.virt; }
  return best;
}
static void sendQuery() {
  Out o = head(P_QUERY);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(MP_PORT);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); sendTo(o, a);
  for (auto& n : nets()) { a.sin_addr = n.bcast.sin_addr; sendTo(o, a); }
}
void mpSearch(bool on) {
  if (on == sSearching) return;
  sSearching = on; sGames.clear(); sQuerySent = 0;
  std::string e;
  if (on && !mpBusy()) openSock(0, e);
  else if (!on && !mpBusy() && sSock >= 0) { netClose(sSock); sSock = -1; }
}

// ---------------------------------------------------------------- session
static std::string cleanName(std::string n) {
  while (!n.empty() && n.back() == ' ') n.pop_back();
  while (!n.empty() && n[0] == ' ') n.erase(0, 1);
  if (n.size() > 14) n.resize(14);
  return n.empty() ? "Pilot" : n;
}
static bool craftOk(int c) { return c == M_F16 || c == M_F22 || c == M_A10 || c == M_AH64 || c == M_UH60 || c == M_NOVA; }
static void reset() {
  for (int i = 0; i < MP_MAX; i++) { sPl[i] = MpPlayer(); sPeer[i] = Peer(); sRem[i] = Remote(); }
  sHosting = sWorld = sJoining = false; sToken = 0; sMe = 0; sBannerT = 0; sWait = sSafe = 0; sLastHitBy = -1; sLastHitAge = 99; sNewRound = false; sMine = NetState();
}
static int count() { int n = 0; for (auto& p : sPl) n += p.used; return n; }
static int pickTeam() {
  if (!sCfg.teams) return 0;
  int a = 0, b = 0; for (auto& p : sPl) if (p.used) { a += p.team == 1; b += p.team == 2; }
  return a <= b ? 1 : 2;
}
static std::string mapText(const MpConfig& c) {
  return c.theme == 1 ? "Desert island" : (c.theme == 2 ? "Arctic island" : "Green island");
}
bool mpHost(const MpConfig& c, const std::string& name, int craft, std::string& err) {
  mpLeave(); mpSearch(false);
  if (!openSock(MP_PORT, err)) return false;
  reset(); sCfg = c; sHosting = true; sMyName = cleanName(name); sMyCraft = craft; sToken = rnd() | 1;
  sPl[0].used = true; sPl[0].name = sMyName; sPl[0].team = pickTeam(); if (c.teams) sPl[0].team = 1; sPl[0].craft = craft;
  return true;
}
bool mpJoin(const std::string& addr, const std::string& name, int craft, std::string& err) {
  mpLeave(); mpSearch(false);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(MP_PORT);
  if (inet_pton(AF_INET, addr.c_str(), &a.sin_addr) != 1) { err = "Type an address like 192.168.1.20"; return false; }
  if (!isLocal(a)) { err = "That address is not on a local network"; return false; }
  if (!openSock(0, err)) return false;
  reset(); sHostAddr = a; sJoining = true; sJoinSince = now(); sJoinSent = 0; sMyName = cleanName(name); sMyCraft = craft;
  return true;
}
void mpLeave() {
  if (sHosting) { for (int i = 1; i < MP_MAX; i++) if (sPl[i].used) for (int k = 0; k < 3; k++) { Out o = head(P_BYE); o.v(sPeer[i].token); sendTo(o, sPeer[i].addr); } }
  else if (sToken) for (int k = 0; k < 3; k++) { Out o = head(P_BYE); o.v(sToken); sendTo(o, sHostAddr); }
  bool had = mpBusy();
  reset();
  if (had && sSock >= 0) { netClose(sSock); sSock = -1; }
  sSearching = false;
}

// ---------------------------------------------------------------- aircraft state
static void putState(Out& o, const NetState& s) {
  o.v(s.t); o.v3(s.at); o.v3(s.vel);
  for (float f : {s.q.w, s.q.x, s.q.y, s.q.z}) o.v<int16_t>((int16_t)lroundf(clampf(f, -1, 1) * 32000));
  o.v3(s.w); o.v(s.flags); o.v(s.throttle); o.v(s.hp); o.v(s.ab);
}
static NetState getState(In& i) {
  NetState s; s.t = i.v<uint32_t>(); s.at = i.v3(200000); s.vel = i.v3(3000);
  float q[4]; for (float& f : q) f = i.v<int16_t>() / 32000.f;
  s.q.w = q[0]; s.q.x = q[1]; s.q.y = q[2]; s.q.z = q[3];
  if (q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3] < 0.5f) i.ok = false; else s.q = qnorm(s.q);
  s.w = i.v3(50); s.flags = i.v<uint8_t>(); s.throttle = i.v<uint8_t>(); s.hp = i.v<uint8_t>(); s.ab = i.v<uint8_t>();
  return s;
}

// ---------------------------------------------------------------- events
static void broadcast(const Out& o, int except = -1) { for (int i = 1; i < MP_MAX; i++) if (sPl[i].used && i != except) sPeer[i].ch.push(o); }
static Out rosterEvent() {
  Out o; o.v<uint8_t>(E_ROSTER);
  o.v<uint8_t>((uint8_t)count());
  for (int i = 0; i < MP_MAX; i++) if (sPl[i].used) {
    MpPlayer& p = sPl[i]; o.v<uint8_t>((uint8_t)i); o.s(p.name); o.v<uint8_t>((uint8_t)p.team); o.v<uint8_t>((uint8_t)p.craft); o.v<int16_t>((int16_t)p.kills); o.v<int16_t>((int16_t)p.deaths); o.v<uint16_t>((uint16_t)std::min(p.ping, 9999));
  }
  return o;
}
static void sendRoster() { broadcast(rosterEvent()); sRosterAt = now(); }
static void dropUnit(int i) {
  if (sWorld) if (Unit* u = U(sPl[i].unit)) { u->alive = false; u->visible = false; for (auto& p : G.projs) if (p.target == u->id) p.target = -1; }
  sPl[i].alive = false;
}
static void setRelations() {                               // who is an enemy, seen from this player
  if (!sWorld) return;
  for (int i = 0; i < MP_MAX; i++) if (i != sMe && sPl[i].used) if (Unit* u = U(sPl[i].unit)) u->team = sCfg.teams && sPl[i].team == sPl[sMe].team ? T_FRIEND : T_ENEMY;
}
static void showDeath(int victim, int killer) {
  if (!sPl[victim].used) return;
  if (sWorld) {
    if (victim != sMe) if (Unit* u = U(sPl[victim].unit)) if (u->alive) { explode(u->pos, 14.f, 0, -1, T_NEUTRAL, 1.f); }
    std::string v = victim == sMe ? "YOU" : sPl[victim].name;
    bool byMe = killer == sMe && victim != sMe;
    if (killer < 0 || killer == victim) addMsg(v + " CRASHED", 0xFFC0C0C0u);
    else addMsg((byMe ? std::string("YOU") : sPl[killer].name) + " SHOT DOWN " + v, byMe ? 0xFF60FF60u : (victim == sMe ? 0xFF6060FFu : 0xFFFFFFFFu));
    if (byMe) { G.kills++; G.score += 100; }
  }
  if (victim != sMe) dropUnit(victim);
}
static void showWin(const std::string& t) { sBanner = t; sBannerT = 9.f; }
static void hostDeath(int victim, int killer) {            // host only: keep score
  if (killer < 0 || killer >= MP_MAX || !sPl[killer].used || (sCfg.teams && sPl[killer].team == sPl[victim].team)) killer = victim;
  bool counts = sBannerT <= 0;                             // between rounds the final scores stay up
  if (counts) { sPl[victim].deaths++; if (killer != victim) sPl[killer].kills++; }
  Out o; o.v<uint8_t>(E_DEATH); o.v<uint8_t>((uint8_t)victim); o.v<uint8_t>((uint8_t)killer); broadcast(o);
  showDeath(victim, killer);
  if (counts && sCfg.killLimit > 0 && killer != victim) {
    int k = 0; if (sCfg.teams) { for (auto& p : sPl) if (p.used && p.team == sPl[killer].team) k += p.kills; } else k = sPl[killer].kills;
    if (k >= sCfg.killLimit) {
      std::string w = sCfg.teams ? (sPl[killer].team == 1 ? "BLUE TEAM WINS" : "RED TEAM WINS") : sPl[killer].name + " WINS THE BATTLE";
      Out e; e.v<uint8_t>(E_WIN); e.s(w); broadcast(e); showWin(w); sNewRound = true;
    }
  }
  sendRoster();
}
static void takeHit(int from, float dmg) {
  Unit* u = playerUnit();
  if (!sWorld || !u || u->onGround || sSafe > 0 || sBannerT > 6.f) return;
  if (sCfg.teams && sPl[from].team == sPl[sMe].team) return;
  sLastHitBy = from; sLastHitAge = 0;
  damageUnit(u->id, dmg, -1);
}
struct FireInfo { uint32_t id; uint8_t w; int8_t target; V3 at; V3 vel; };
static void putFire(Out& o, int who, const FireInfo& f) { o.v<uint8_t>(E_FIRE); o.v<uint8_t>((uint8_t)who); o.v(f.id); o.v(f.w); o.v(f.target); o.v3(f.at); o.v3(f.vel); }
static void showFire(int who, const FireInfo& f) {
  if (!sWorld || who == sMe || G.projs.size() > 1500) return;
  Proj p; p.alive = true; p.remote = true; p.netId = f.id; p.wt = (WType)f.w; p.shooter = who;
  p.kind = f.w == W_ROCKET ? PK_ROCKET : (f.w == W_SRAAM ? PK_MISSILE : PK_BOMB);
  p.pos = p.prev = f.at; p.vel = f.vel;
  p.life = f.w == W_ROCKET ? 7.f : (f.w == W_SRAAM ? 12.f : 60.f); p.blast = f.w == W_ROCKET ? 16.f : (f.w == W_SRAAM ? 18.f : 45.f);
  if (f.target >= 0 && f.target < MP_MAX) p.target = f.target == sMe ? G.player : sPl[f.target].unit;
  p.q = qlook(norm(p.vel));
  G.projs.push_back(p); playSound(3, p.pos, 0.25f);
}
// Flares: each homing missile close by is fooled or not by the same dice on every computer.
static void showFlare(int who, uint32_t n) {
  if (!sWorld) return;
  Unit* u = who == sMe ? playerUnit() : U(sPl[who].unit);
  if (!u || !u->alive) return;
  flareBurst(*u);
  for (auto& p : G.projs) if (p.alive && p.kind == PK_MISSILE && p.target == u->id && dist(p.pos, u->pos) < 3500.f && hash32(p.netId * 31u + n) % 100 < 65) { p.target = -1; if (who == sMe) addMsg("FLARES FOOLED THE MISSILE", 0xFF60FF60u); }
}

// One event from player `from` (host) or from the host itself (client). Returns false if malformed.
static bool handleEvent(int from, In in) {
  uint8_t t = in.v<uint8_t>();
  if (sHosting) {
    if (t == E_FIRE) {
      in.v<uint8_t>(); FireInfo f; f.id = in.v<uint32_t>(); f.w = in.v<uint8_t>(); f.target = in.v<int8_t>(); f.at = in.v3(200000); f.vel = in.v3(3000);
      if (!in.ok || (f.w != W_ROCKET && f.w != W_SRAAM && f.w != W_BOMB) || f.target >= MP_MAX) return false;
      Out o; putFire(o, from, f); broadcast(o, from); showFire(from, f);
    } else if (t == E_FLARE) {
      in.v<uint8_t>(); uint32_t n = in.v<uint32_t>(); if (!in.ok) return false;
      Out o; o.v<uint8_t>(E_FLARE); o.v<uint8_t>((uint8_t)from); o.v(n); broadcast(o, from); showFlare(from, n);
    } else if (t == E_HIT) {
      int v = in.v<uint8_t>(); in.v<uint8_t>(); float d = in.f(400);
      if (!in.ok || v >= MP_MAX || d < 0) return false;
      if (!sPl[v].used || v == from) return true;
      if (v == 0) takeHit(from, d); else { Out o; o.v<uint8_t>(E_HIT); o.v<uint8_t>((uint8_t)v); o.v<uint8_t>((uint8_t)from); o.v(d); sPeer[v].ch.push(o); }
    } else if (t == E_DEATH) {
      in.v<uint8_t>(); int k = in.v<uint8_t>(); if (!in.ok) return false;
      hostDeath(from, k);
    } else if (t == E_CRAFT) {
      int c = in.v<uint8_t>(); if (!in.ok || !craftOk(c)) return false;
      sPl[from].craft = c; sendRoster();
    } else return false;
    return true;
  }
  if (t == E_FIRE) {
    int who = in.v<uint8_t>(); FireInfo f; f.id = in.v<uint32_t>(); f.w = in.v<uint8_t>(); f.target = in.v<int8_t>(); f.at = in.v3(200000); f.vel = in.v3(3000);
    if (!in.ok || who >= MP_MAX || (f.w != W_ROCKET && f.w != W_SRAAM && f.w != W_BOMB)) return false;
    showFire(who, f);
  } else if (t == E_FLARE) { int who = in.v<uint8_t>(); uint32_t n = in.v<uint32_t>(); if (!in.ok || who >= MP_MAX) return false; showFlare(who, n);
  } else if (t == E_HIT) { in.v<uint8_t>(); int by = in.v<uint8_t>(); float d = in.f(400); if (!in.ok || by >= MP_MAX || d < 0) return false; takeHit(by, d);
  } else if (t == E_DEATH) { int v = in.v<uint8_t>(), k = in.v<uint8_t>(); if (!in.ok || v >= MP_MAX || k >= MP_MAX) return false; showDeath(v, k);
  } else if (t == E_WIN) { std::string s = in.s(); if (!in.ok) return false; showWin(s);
  } else if (t == E_ROSTER) {
    int n = in.v<uint8_t>(); if (n > MP_MAX) return false;
    bool here[MP_MAX] = {};
    for (int k = 0; k < n; k++) {
      int i = in.v<uint8_t>(); MpPlayer p; p.name = in.s(); p.team = in.v<uint8_t>(); p.craft = in.v<uint8_t>(); p.kills = in.v<int16_t>(); p.deaths = in.v<int16_t>(); p.ping = in.v<uint16_t>();
      if (!in.ok || i >= MP_MAX || !craftOk(p.craft) || p.team > 2) return false;
      here[i] = true; MpPlayer& q = sPl[i];
      if (!q.used && sWorld && i != sMe) addMsg(p.name + " JOINED", 0xFFFFC878u);
      p.used = true; p.unit = q.unit; p.alive = q.alive; q = p;
    }
    for (int i = 0; i < MP_MAX; i++) if (sPl[i].used && !here[i]) { if (sWorld) addMsg(sPl[i].name + " LEFT", 0xFFFFC878u); dropUnit(i); sPl[i].used = false; sRem[i].have = false; }
    setRelations();
  } else return false;
  return true;
}
static void sendEvent(const Out& o) { if (!sHosting) sPeer[0].ch.push(o); else { In i{o.b.data(), o.b.size()}; handleEvent(0, i); } }

// ---------------------------------------------------------------- packets
static void gotState(int i, const NetState& s) {
  Remote& r = sRem[i];
  if (r.have && (int32_t)(s.t - r.s.t) <= 0 && now() - r.seen < 1000) return;   // late or repeated (after a second of only those, the last time was wrong)
  V3 before; bool smoothIt = false;
  Unit* u = sWorld ? U(sPl[i].unit) : nullptr;
  if (r.have && u && u->alive) { before = u->pos; smoothIt = true; }
  double off = (double)now() - s.t;
  if (!r.have || fabs(off - r.offset) > 2000) r.offset = off; else r.offset = std::min(off, r.offset + 0.2);   // fastest delivery seen lately
  r.s = s; r.have = true; r.seen = now();
  r.err = smoothIt ? before : V3(1e9f, 0, 0);              // turned into an offset in place()
}
static void place(int i, float dt) {                       // show another player's aircraft where it should be now
  MpPlayer& p = sPl[i]; Remote& r = sRem[i];
  bool alive = r.have && (r.s.flags & F_ALIVE);
  if (!alive) { if (p.alive) dropUnit(i); return; }
  Unit* u = U(p.unit);
  if (!u || u->type != p.craft) {
    if (u) { u->alive = false; u->visible = false; }
    p.unit = spawnUnit(p.craft, T_ENEMY, r.s.at, 0, AI_NET, true); u = U(p.unit);
    snprintf(u->name, sizeof u->name, "%s", p.name.c_str()); setRelations(); p.alive = false;
  }
  float age = clampf((float)((double)now() - r.s.t - r.offset) * 0.001f, 0.f, 0.6f);
  V3 base = r.s.at, v = r.s.vel; Q tq = r.s.q;
  Q nq = tq; float left = age; while (left > 0.001f) { float h = std::min(left, 0.05f); nq = qintegrate(nq, r.s.w, h); left -= h; }
  Q half = qslerp(tq, nq, 0.5f);                            // the path curves with the turn
  V3 vb = qrot(qconj(tq), v);
  bool jet = gDefs[p.craft].kind == K_JET;
  V3 pos = base + (jet ? qrot(half, vb) : v) * age;
  if (!p.alive) { u->alive = true; u->visible = true; p.alive = true; r.err = V3(); u->q = nq; }
  else if (r.err.x > 1e8f) r.err = V3();
  else if (r.s.t != u->netT) { r.err = r.err - pos; if (len(r.err) > 60.f) r.err = V3(); }
  u->netT = r.s.t;
  r.err = r.err * expf(-dt * 9.f);
  u->pos = pos + r.err; u->q = qslerp(u->q, nq, 1.f - expf(-dt * 22.f)); u->vel = jet ? qrot(nq, vb) : v; u->w = r.s.w;
  u->speed = len(u->vel); u->agl = u->pos.y - gWorld.floorAt(u->pos);
  u->hp = r.s.hp / 255.f * u->maxHp; u->onGround = r.s.flags & F_GROUND; u->throttle = r.s.throttle / 255.f; u->ab = r.s.ab / 255.f;
  u->anim.gear += clampf(((r.s.flags & F_GEAR) ? 1.f : 0.f) - u->anim.gear, -dt * 0.6f, dt * 0.6f); u->gearPos = u->anim.gear;
  u->anim.throttle = u->kind == K_HELI ? 1.f : u->throttle; u->anim.ab = u->ab; u->anim.noFlame = false;
  u->anim.elev = clampf(r.s.w.x * 1.5f, -1, 1); u->anim.ail = clampf(-r.s.w.z * 0.4f, -1, 1); u->anim.rud = clampf(-r.s.w.y, -1, 1);
  if (u->kind == K_HELI) { u->rotorSpd = 1.f; u->anim.rotor += dt * 30.f; u->anim.tail += dt * 70.f; if (u->anim.gear < 1.f) u->anim.gear = 1.f; }
  // the X-77's powers, for show; its shield already counts on its own computer
  bool nova = hasPowers(p.craft), live = now() - r.seen < 300;
  u->shieldOn = nova && (r.s.flags & F_SHIELD); u->boosting = nova && live && (r.s.flags & F_BOOST);
  u->beamOn = nova && live && (r.s.flags & F_GUN);
  if (u->beamOn) laserTrace(*u, true, u->beamEnd);
  // their cannon: tracers for show, their own computer decides the hits
  r.gun -= dt;
  if (!nova && (r.s.flags & F_GUN) && now() - r.seen < 300 && r.gun <= 0 && G.projs.size() < 1500) {
    r.gun = 0.07f; static int n = 0; n++;
    Proj b; b.alive = true; b.remote = true; b.kind = PK_BULLET; b.shooter = i; b.pos = b.prev = u->pos + qrot(u->q, gModels[u->type].muzzle);
    Rng rg(n * 7919u); b.vel = u->vel + norm(qfwd(u->q) + V3(rg.range(-.004f, .004f), rg.range(-.004f, .004f), rg.range(-.004f, .004f))) * 900.f; b.life = 2.2f; b.tracer = n & 1;
    G.projs.push_back(b); playSound(2, b.pos, 0.2f);
  }
}
static void sendData(Peer& p, bool host, int self) {
  Out o = head(P_DATA); o.v(p.token); o.v(now()); o.v(p.echo); o.v(p.ch.inSeq);
  // states first, then as many waiting events as fit
  if (!host) { bool h = sWorld; o.v<uint8_t>(h ? 1 : 0); if (h) { o.v<uint8_t>((uint8_t)sMe); putState(o, sMine); } }
  else {
    size_t at = o.b.size(); uint8_t n = 0; o.v<uint8_t>(0);
    for (int i = 0; i < MP_MAX; i++) if (i != self && sPl[i].used && (i == 0 ? sWorld : sRem[i].have)) { o.v<uint8_t>((uint8_t)i); putState(o, i == 0 ? sMine : sRem[i].s); n++; }
    o.b[at] = n;
  }
  size_t at = o.b.size(); uint8_t n = 0; o.v<uint8_t>(0);
  for (auto& e : p.ch.out) { if (n >= 40 || o.b.size() + e.second.size() + 6 > 1380) break; o.v(e.first); o.v<uint16_t>((uint16_t)e.second.size()); o.raw(e.second.data(), e.second.size()); n++; }
  o.b[at] = n;
  sendTo(o, p.addr);
}
static void readData(Peer& p, int from, In in) {
  uint32_t t = in.v<uint32_t>(), echo = in.v<uint32_t>(), ack = in.v<uint32_t>();
  if (!in.ok) return;
  p.heard = now(); p.echo = t;
  if ((int32_t)(ack - p.ch.outSeq) <= 0) p.ch.acked(ack);
  if (sHosting && echo) { int rt = (int)(now() - echo); if (rt >= 0 && rt < 5000) sPl[from].ping = (sPl[from].ping * 7 + rt) / 8; }
  int n = in.v<uint8_t>(); if (n > MP_MAX) return;
  for (int k = 0; k < n; k++) {
    int id = in.v<uint8_t>(); NetState s = getState(in);
    if (!in.ok) return;
    if (sHosting) { if (id == from) { p.ready = true; gotState(from, s); } }
    else if (id < MP_MAX && id != sMe && sPl[id].used) gotState(id, s);
  }
  int m = in.v<uint8_t>();
  for (int k = 0; k < m && in.ok; k++) {
    uint32_t seq = in.v<uint32_t>(); size_t len = in.v<uint16_t>();
    if (!in.ok || len > in.n) return;
    In e{in.p, len}; in.p += len; in.n -= len;
    if (seq != p.ch.inSeq + 1) continue;                   // seen already, or something before it is missing
    p.ch.inSeq = seq;
    if (sHosting && ++p.burst > 400) continue;             // flooding
    handleEvent(from, e);
  }
}
static void hostRemove(int i, const char* why) {
  addMsg(sPl[i].name + why, 0xFFFFC878u); dropUnit(i); sPl[i] = MpPlayer(); sPeer[i] = Peer(); sRem[i] = Remote(); sendRoster();
}
static void hostJoin(In in, const sockaddr_in& a) {
  uint32_t nonce = in.v<uint32_t>(); std::string name = cleanName(in.s()); int craft = in.v<uint8_t>();
  if (!in.ok || !craftOk(craft)) return;
  int id = -1;
  for (int i = 1; i < MP_MAX; i++) if (sPl[i].used && sameAddr(sPeer[i].addr, a)) id = i;   // our welcome was lost: send it again
  if (id < 0) {
    const char* no = nullptr;
    for (int i = 1; i < MP_MAX && id < 0; i++) if (!sPl[i].used) id = i;
    if (!no && id < 0) no = "The battle is full";
    if (no) { Out o = head(P_REFUSE); o.v(nonce); std::string s = no; o.v<uint8_t>((uint8_t)s.size()); o.raw(s.data(), s.size()); sendTo(o, a); return; }
    std::string base = name; for (int k = 2;; k++) { bool dup = false; for (auto& p : sPl) if (p.used && p.name == name) dup = true; if (!dup) break; name = base.substr(0, 12) + " " + std::to_string(k); }
    int team = pickTeam();
    sPl[id] = MpPlayer(); sPl[id].used = true; sPl[id].name = name; sPl[id].team = team; sPl[id].craft = craft;
    sPeer[id] = Peer(); sPeer[id].addr = a; sPeer[id].token = rnd() | 1; sPeer[id].heard = now(); sRem[id] = Remote();
    if (sWorld) addMsg(name + " JOINED", 0xFFFFC878u);
    sendRoster();
  }
  Out o = head(P_WELCOME); o.v(nonce); o.v(sPeer[id].token); o.v<uint8_t>((uint8_t)id); o.v<uint8_t>((uint8_t)sPl[id].team);
  o.v(sCfg.seed); o.v(sWorldSum); o.v<uint8_t>((uint8_t)sCfg.theme); o.v<uint8_t>((uint8_t)sCfg.tod); o.v<uint8_t>((uint8_t)sCfg.wx); o.v<uint8_t>(sCfg.teams); o.v<uint8_t>((uint8_t)sCfg.killLimit);
  sendTo(o, a);
}

int mpPoll(std::string& why) {
  static uint32_t nonce = 0;
  uint32_t t = now(); int result = MPE_NONE;
  if (sSock < 0) return result;
  if (sSearching && !mpBusy()) {
    if (!sQuerySent || t - sQuerySent > 1000) { sendQuery(); sQuerySent = t; }
    sGames.erase(std::remove_if(sGames.begin(), sGames.end(), [t](const MpGame& g) { return t - g.seen > 4000; }), sGames.end());
  }
  if (sJoining) {
    if (!sJoinSent || t - sJoinSent > 400) {
      if (!sJoinSent) nonce = rnd();
      Out o = head(P_JOIN); o.v(nonce); o.s(sMyName); o.v<uint8_t>((uint8_t)sMyCraft); sendTo(o, sHostAddr); sJoinSent = t;
    }
    if (t - sJoinSince > 8000) { why = "No answer from " + addrText(sHostAddr) + ". Is the battle running, and is its firewall letting UDP port 47800 in?"; mpLeave(); return MPE_ENDED; }
  }
  uint8_t buf[2048];
  for (int k = 0; k < 400 && sSock >= 0; k++) {
    sockaddr_in a{}; socklen_t al = sizeof a;
    int n = (int)recvfrom(sSock, (char*)buf, sizeof buf, 0, (sockaddr*)&a, &al);
    if (n < 0) { if (netSkip()) continue; break; }
    if (n < 6 || !isLocal(a)) continue;
    In in{buf, (size_t)n};
    if (in.v<uint32_t>() != MAGIC) continue;
    uint8_t ver = in.v<uint8_t>(), type = in.v<uint8_t>();
    if (sHosting) {
      if (type == P_QUERY) { Out o = head(P_GAME); o.s(sPl[0].name); o.s(mapText(sCfg)); o.v<uint8_t>((uint8_t)count()); o.v<uint8_t>(sCfg.teams); sendTo(o, a); continue; }
      if (ver != VERSION) { if (type == P_JOIN) { Out o = head(P_REFUSE); o.v(in.v<uint32_t>()); std::string s = "The two computers have different versions of the game"; o.v<uint8_t>((uint8_t)s.size()); o.raw(s.data(), s.size()); sendTo(o, a); } continue; }
      if (type == P_JOIN) { hostJoin(in, a); continue; }
      uint32_t tok = in.v<uint32_t>(); int from = -1;
      for (int i = 1; i < MP_MAX; i++) if (sPl[i].used && sPeer[i].token == tok && sameAddr(sPeer[i].addr, a)) from = i;
      if (from < 0) continue;
      if (type == P_BYE) hostRemove(from, " LEFT"); else if (type == P_DATA) readData(sPeer[from], from, in);
      continue;
    }
    if (type == P_GAME && sSearching && !mpBusy()) {
      MpGame g; g.name = in.s(); g.map = in.s(); g.players = in.v<uint8_t>(); g.teams = in.v<uint8_t>(); g.addr = addrText(a); g.sameVersion = ver == VERSION; g.seen = t;
      if (!in.ok) continue;
      bool found = false;                                  // one computer can answer on several of its networks
      for (auto& q : sGames) if (q.addr == g.addr || (q.name == g.name && q.map == g.map && (g.addr == "127.0.0.1" || g.addr.compare(0, 4, "172.") == 0))) { if (q.addr == g.addr) q = g; else q.seen = t; found = true; break; }
      if (!found && sGames.size() < 20) sGames.push_back(g);
      continue;
    }
    if (ver != VERSION && type != P_REFUSE) continue;
    if (!sameAddr(a, sHostAddr)) continue;
    if (sJoining && (type == P_WELCOME || type == P_REFUSE)) {
      if (in.v<uint32_t>() != nonce) continue;
      if (type == P_REFUSE) { size_t l = in.v<uint8_t>(); why.clear(); for (size_t i = 0; i < l && i < in.n; i++) why += in.p[i] >= 32 && in.p[i] < 127 ? (char)in.p[i] : '?'; mpLeave(); return MPE_ENDED; }
      uint32_t tok = in.v<uint32_t>(); int id = in.v<uint8_t>(), team = in.v<uint8_t>(); MpConfig c; c.seed = in.v<uint32_t>(); uint32_t sum = in.v<uint32_t>(); c.theme = in.v<uint8_t>(); c.tod = in.v<uint8_t>(); c.wx = in.v<uint8_t>(); c.teams = in.v<uint8_t>(); c.killLimit = in.v<uint8_t>();
      if (!in.ok || !tok || id < 1 || id >= MP_MAX || team > 2 || c.theme > 2 || c.tod > 3 || c.wx > 3) continue;
      sJoining = false; sCfg = c; sWorldSum = sum; sMe = id; sPl[id].team = team; /* decides the starting airbase */ sToken = tok; sPeer[0] = Peer(); sPeer[0].addr = sHostAddr; sPeer[0].token = tok; sPeer[0].heard = t;
      result = MPE_START; break;                           // the rest waits until the world is built
    }
    if (!sToken || in.v<uint32_t>() != sToken) continue;
    if (type == P_BYE) { why = "The host ended the battle"; sToken = 0; mpLeave(); return MPE_ENDED; }
    if (type == P_DATA) readData(sPeer[0], 0, in);
  }
  if (result == MPE_START) return result;
  // silence
  if (sHosting) { for (int i = 1; i < MP_MAX; i++) { sPeer[i].burst = 0; if (sPl[i].used && (now() - sPeer[i].heard > 25000 || sPeer[i].ch.out.size() > 5000)) hostRemove(i, " LOST CONNECTION"); } }
  else if (sToken && now() - sPeer[0].heard > 10000) { why = "Connection to the host was lost"; mpLeave(); return MPE_ENDED; }
  // The host keeps answering while sitting in menus; everybody sends 30 times a second.
  static uint32_t last = 0;
  if (t - last >= 33) {
    last = t - last > 100 ? t : last + 33;
    if (sHosting) { if (t - sRosterAt > 2000) sendRoster(); for (int i = 1; i < MP_MAX; i++) if (sPl[i].used) sendData(sPeer[i], true, i); }
    else if (sToken) sendData(sPeer[0], false, sMe);
  }
  return result;
}

// ---------------------------------------------------------------- playing
static uint32_t worldSum() {                               // to notice if two computers built different islands
  uint32_t h = 1;
  auto add = [&](float v) { h = hash32(h * 31u + (uint32_t)(int)lroundf(v)); };
  for (auto& b : G.bases) { add(b.pos.x); add(b.pos.z); add(b.groundY); add(b.yaw * 100); }
  for (int i = -8; i <= 8; i++) for (int j = -8; j <= 8; j++) add(gWorld.groundAt(i * 2500.f, j * 2500.f) * 0.2f);
  return h;
}
void mpWorldReady() {
  uint32_t sum = worldSum();
  if (sHosting) sWorldSum = sum;
  else if (sum != sWorldSum) fprintf(stderr, "island differs from the host's\n"), addMsg("WARNING: YOUR ISLAND IS NOT EXACTLY THE HOST'S - USE THE SAME VERSION", 0xFF40C0FFu);
  sWorld = true; sPeer[0].heard = now();
  for (auto& p : sPl) { p.unit = -1; p.alive = false; }
  if (sHosting) for (int i = 1; i < MP_MAX; i++) sPeer[i].heard = now();
  mpSpawn(sMyCraft);
}
void mpSpawn(int craft) {
  if (!sWorld || !craftOk(craft)) return;
  if (Unit* o = U(G.player)) { o->alive = false; o->isPlayer = false; o->visible = false; }
  sMyCraft = craft; sPl[sMe].craft = craft; G.craft = craft;
  Out e; e.v<uint8_t>(E_CRAFT); e.v<uint8_t>((uint8_t)craft); sendEvent(e);
  // parked at an airbase: teams have one each, otherwise everybody shares the home base. Every player has their own spot.
  const Base& b = G.bases[sCfg.teams && sPl[sMe].team == 2 && G.bases.size() > 1 ? 1 : 0];
  bool heli = gDefs[craft].kind == K_HELI;
  int id = heli ? spawnParked(craft, b, (sMe % 6) * 32.f, (sMe / 6) * 32.f) : spawnParked(craft, b, (sMe / 2) * 45.f, sMe % 2 ? 11.f : -11.f);
  Unit* u = U(id); u->isPlayer = true; G.player = id;
  if (!heli) { u->wantGear = true; u->gearPos = 1; u->cThrottle = 0; }
  u->assist = gSet.assist;
  G.respawn = false; G.autopilot = false; G.target = -1; G.stickX = G.stickY = 0; G.hurt = 0; G.flash = 0;
  sSafe = kSafeAir; sParked = true; G.tipT = 0; G.resupplied = true; sWait = 0; sFlares = 10; sLastHitBy = -1; sLastHitAge = 99;
}
void mpPlayerDied() {
  if (!sWorld) return;
  sWait = 3.f;
  int k = sLastHitBy >= 0 && sLastHitAge < 12.f ? sLastHitBy : sMe;
  sLastHitBy = -1;
  Out o; o.v<uint8_t>(E_DEATH); o.v<uint8_t>((uint8_t)sMe); o.v<uint8_t>((uint8_t)k); sendEvent(o);
  for (auto& p : G.projs) if (p.target == G.player) p.target = -1;
}
void mpFired(Proj& p) {
  if (!sWorld || p.kind == PK_BULLET) return;
  sSafe = 0; sParked = false;
  p.netId = ((uint32_t)sMe << 24) | (++sShot & 0xFFFFFF);
  FireInfo f; f.id = p.netId; f.w = (uint8_t)p.wt; f.target = (int8_t)mpPlayerOf(p.target); f.at = p.pos; f.vel = p.vel;
  Out o; putFire(o, sMe, f);
  sendEvent(o);
}
void mpHitUnit(int unit, float dmg) {
  int v = mpPlayerOf(unit); if (v < 0) return;
  Out o; o.v<uint8_t>(E_HIT); o.v<uint8_t>((uint8_t)v); o.v<uint8_t>((uint8_t)sMe); o.v(clampf(dmg, 0, 400)); sendEvent(o);
  if (Unit* u = U(unit)) { u->hitFlash = 0.3f; u->shieldHit = 1.f; }
}
bool mpMissileWarning(float* metres, float* bearing) {
  Unit* u = playerUnit(); if (!u || u->onGround) return false;
  const Proj* m = nullptr;
  for (auto& p : G.projs) if (p.alive && (p.remote || p.hostile) && p.kind == PK_MISSILE && p.target == G.player && (!m || dist(p.pos, u->pos) < dist(m->pos, u->pos))) m = &p;
  if (!m) return false;
  if (metres) *metres = dist(m->pos, u->pos);
  if (bearing) { V3 f = qfwd(u->q), d = m->pos - u->pos; *bearing = wrapPi(atan2f(d.x, -d.z) - atan2f(f.x, -f.z)); }
  return true;
}
bool mpUnitSafe(int unit) { int i = mpPlayerOf(unit); return i >= 0 && (sRem[i].s.flags & (F_SAFE | F_GROUND)); }
void mpPlayerFlare() {
  if (!sWorld || !playerUnit() || sFlareCool > 0) return;
  if (sFlares <= 0) { addMsg("OUT OF FLARES", 0xFF40C0FFu); return; }
  sFlares--; sFlareCool = 0.7f;
  uint32_t n = rnd();
  Out o; o.v<uint8_t>(E_FLARE); o.v<uint8_t>((uint8_t)sMe); o.v(n); sendEvent(o);
  if (!sHosting) showFlare(sMe, n);
}
void mpFrame(float dt, bool trigger) {
  if (!sWorld) return;
  sSafe = std::max(0.f, sSafe - dt); sWait = std::max(0.f, sWait - dt); sFlareCool = std::max(0.f, sFlareCool - dt); sBannerT = std::max(0.f, sBannerT - dt); sLastHitAge += dt;
  if (sHosting && sNewRound && sBannerT <= 0) { sNewRound = false; for (auto& p : sPl) p.kills = p.deaths = 0; sendRoster(); }
  for (int i = 0; i < MP_MAX; i++) if (i != sMe && sPl[i].used) place(i, dt);
  Unit* u = playerUnit();
  if (u) {
    if (hasPowers(u->type)) trigger = u->beamOn;
    // nobody can be hurt on the ground, and after a full stop also not while taking off again
    if (u->onGround) { if (u->speed < 4.f) sParked = true; sSafe = std::max(sSafe, 0.4f); trigger = false; }
    else if (u->agl > 15.f) sParked = false;
    if (sParked) sSafe = kSafeAir;
    if (trigger) { sSafe = 0; sParked = false; }
    if (G.resupplied) sFlares = 10;
    // mid-air collision: each pilot judges their own aircraft
    if (sSafe <= 0) for (int i = 0; i < MP_MAX; i++) if (i != sMe && sPl[i].alive) if (Unit* o = U(sPl[i].unit)) if (o->alive && !(sRem[i].s.flags & F_SAFE) && dist(o->pos, u->pos) < (o->radius + u->radius) * 0.5f) { killUnit(u->id, -1); u = nullptr; break; }
  }
  sPl[sMe].alive = u != nullptr; sPl[sMe].unit = G.player;
  sMine.t = now(); sMine.flags = 0;
  if (Unit* m = u) {
    sMine.at = m->pos; sMine.vel = m->vel; sMine.q = m->q; sMine.w = m->w;
    sMine.flags = F_ALIVE | (trigger && m->ammo[W_GUN] > 0 ? F_GUN : 0) | (m->gearPos > 0.5f ? F_GEAR : 0) | (sSafe > 0 ? F_SAFE : 0) | (m->onGround ? F_GROUND : 0) | (m->shieldOn ? F_SHIELD : 0) | (m->boosting ? F_BOOST : 0);
    sMine.throttle = (uint8_t)(sat(m->throttle) * 255); sMine.ab = (uint8_t)(sat(m->ab) * 255); sMine.hp = (uint8_t)(sat(m->hp / m->maxHp) * 254 + 1);
  }
}
