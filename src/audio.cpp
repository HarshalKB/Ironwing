// Procedural audio: engines, rotors, wind, warnings, impacts.
// The steady sounds stay soft and airy and leave room on top; short sounds rise above them, and the engine dips a little meanwhile.
#include "audio.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

static SDL_AudioDeviceID sDev = 0;
static AudioParams sTarget;                                // written under the device lock
static float sBoomNew = 0, sThudNew = 0;
static const float SR = 44100.f, TAU = 6.2831853f;

static uint32_t sSeed = 12345;
static inline float rnd() { sSeed = sSeed * 1664525u + 1013904223u; return ((sSeed >> 8) & 0xFFFF) / 32768.f - 1.f; }

// a value that glides to its target without corners (two smoothing steps)
struct Glide {
  float a = 0, v = 0;
  float to(float t, float k) { a += (t - a) * k; v += (a - v) * k; return v; }
};
static float glideK(float seconds) { return 1.f - expf(-2.f / (seconds * SR)); }

// noise with everything above a cutoff rolled off gently, at the same loudness whatever the cutoff
struct Soft {
  float a = 0, b = 0;
  float run(float n, float hz) { float k = std::min(TAU * hz / SR, 0.5f); a += (n - a) * k; b += (a - b) * k; return b * 0.42f / sqrtf(k); }
};
// removes the deep rumble that only makes speakers rattle
struct LowCut { float l = 0; float run(float s, float hz) { l += (s - l) * (TAU * hz / SR); return s - l; } };
struct Osc { double p = 0; float run(float hz, float mul = 1.f) { p += hz / SR; if (p >= 1) p -= 1; return sinf((float)p * TAU * mul); } float at(float mul) const { return sinf((float)p * TAU * mul); } };

static float finite(float v, float lo, float hi) { return std::isfinite(v) ? std::min(std::max(v, lo), hi) : lo; }   // one bad number must not silence the game for good

static void cb(void*, Uint8* stream, int len) {
  int16_t* out = (int16_t*)stream;
  const int n = len / 4;
  AudioParams t = sTarget;
  t.jet = finite(t.jet, 0, 1); t.ab = finite(t.ab, 0, 1.7f); t.rotor = finite(t.rotor, 0, 1.2f); t.wind = finite(t.wind, 0, 1); t.stall = finite(t.stall, 0, 1);
  t.pullup = finite(t.pullup, 0, 1); t.gear = finite(t.gear, 0, 1); t.missile = finite(t.missile, 0, 1); t.laser = finite(t.laser, 0, 1); t.master = finite(t.master, 0, 1); t.muffle = finite(t.muffle, 0, 1);
  static Glide jet, ab, rotor, wind, laser, master, muffle, duck, gStall, gPull, gGear, gMsl;
  static const float kSlow = glideK(0.6f), kMid = glideK(0.25f), kFast = glideK(0.06f);
  // one set for each ear: the same loudness but separate noise, which sounds wide and soft
  static Soft engS[2], abS[2], windS[2], rotS[2], boomS[2]; static LowCut engC[2], windC[2], abC[2], boomC[2];
  static Osc hum, whine, blade, turb, las, tone[4], thudO, wob1, wob2;
  static double chP[4] = {0, 0, 0, 0};
  static float boomEnv = 0, boomA = 0, thudEnv = 0, thudA = 0;
  if (sBoomNew > boomEnv) boomEnv = finite(sBoomNew, 0, 1);
  if (sThudNew > thudEnv) thudEnv = finite(sThudNew, 0, 1);
  sBoomNew = sThudNew = 0;
  for (int i = 0; i < n; i++) {
    float J = jet.to(t.jet, kSlow), AB = ab.to(t.ab, kSlow), R = rotor.to(t.rotor, kSlow), Wd = wind.to(t.wind, kSlow), L = laser.to(t.laser, kFast);
    float M = master.to(t.master, kMid), Mu = muffle.to(t.muffle, kMid);
    float drift = 1.f + 0.05f * wob1.run(0.13f) + 0.04f * wob2.run(0.31f);   // slow breathing, so long flights do not sound like a machine tone
    float n0[2] = {rnd(), rnd()}, bed[2] = {0, 0}, fx[2] = {0, 0};
    // jet: a rush of air, with a soft hum below and a faint turbine above
    if (J > 0.001f) {
      float lvl = (0.45f + 0.55f * J) * std::min(J * 8.f, 1.f), f = 78.f + 52.f * J;
      hum.run(f);
      float h = (hum.at(1) * 0.40f + hum.at(2) * 0.30f + hum.at(3) * 0.14f) * 0.085f * lvl + whine.run(620.f + 520.f * J) * 0.0022f * lvl;
      for (int c = 0; c < 2; c++) {
        bed[c] += h + engC[c].run(engS[c].run(n0[c], 260.f + 560.f * J), 110.f) * 0.30f * lvl * drift;
        if (AB > 0.001f) bed[c] += abC[c].run(abS[c].run(n0[c], 330.f), 70.f) * 0.17f * AB * drift;
      }
    }
    // rotor: rounded blade beats and a quiet turbine
    if (R > 0.001f) {
      blade.run(5.4f * 4.f * R);
      float x = 0.5f + 0.5f * blade.at(1); x = x * x;
      float tu = turb.run(300.f + 130.f * R) * 0.010f * R;
      for (int c = 0; c < 2; c++) bed[c] += tu + rotS[c].run(n0[c], 520.f) * (0.07f + 0.50f * x) * 1.0f * R * R;
    }
    // wind: brighter and louder with speed
    if (Wd > 0.001f) for (int c = 0; c < 2; c++) bed[c] += windC[c].run(windS[c].run(n0[c ^ 1], 350.f + 900.f * Wd), 220.f) * 0.17f * Wd * Wd * drift;

    if (L > 0.0005f) {                                     // laser: an electric hum
      las.run(1.f); float w = las.at(23.f);
      float s = (las.at(170.f) * 0.35f + sinf((float)las.p * TAU * 340.f + 1.5f * w) * 0.40f + las.at(684.f) * 0.16f) * 0.16f * L;
      fx[0] += s; fx[1] += s;
    }
    // warnings: soft rounded chimes
    auto chime = [&](int k, float on, float rate, float duty, float hz, float amp) {
      if (on < 0.0005f) { chP[k] = 0; return; }
      chP[k] += rate / SR; if (chP[k] >= 1) chP[k] -= 1;
      float s = tone[k].run(hz);
      if (chP[k] < duty) { float e = sinf((float)(chP[k] / duty) * 3.14159265f); s = (s + 0.18f * tone[k].at(2)) * amp * e * e * on; fx[0] += s; fx[1] += s; }
    };
    float mOn = gMsl.to(t.missile > 0 ? 1.f : 0.f, kFast);
    chime(0, mOn, 3.f + 7.f * t.missile, 0.6f, 1050.f, 0.12f);                         // faster as it gets closer
    chime(1, gStall.to(t.stall > 0.5f && t.missile <= 0 ? 1.f : 0.f, kFast), 3.f, 0.55f, 620.f, 0.075f);
    chime(2, gPull.to(t.pullup > 0.5f ? 1.f : 0.f, kFast), 1.6f, 0.45f, 460.f, 0.09f);
    chime(3, gGear.to(t.gear > 0.5f ? 1.f : 0.f, kFast), 1.2f, 0.3f, 330.f, 0.08f);
    // impacts: quick but rounded starts
    boomA += (boomEnv - boomA) * 0.004f; boomEnv *= 0.99994f;
    if (boomA > 0.0003f) for (int c = 0; c < 2; c++) fx[c] += boomC[c].run(boomS[c].run(n0[c], 140.f + 620.f * boomA), 45.f) * 0.85f * boomA;
    thudA += (thudEnv - thudA) * 0.010f; thudEnv *= 0.9992f;
    if (thudA > 0.0003f) { float s = (thudO.run(95.f) * 0.5f + thudO.at(2) * 0.4f + thudO.at(4) * 0.12f) * 0.55f * sqrtf(thudA) * std::min(thudA * 6.f, 1.f); fx[0] += s; fx[1] += s; }

    float busy = std::max(std::max(std::min(boomA * 1.5f, 1.f), std::min(thudA * 3.f, 1.f)), std::max(mOn, L * 0.6f));
    float bg = 1.f - 0.45f * duck.to(busy, kMid);          // the engine makes room
    for (int c = 0; c < 2; c++) {
      float s = bed[c];         // cockpit: only the engine and wind are muffled
      static float m1[2] = {0, 0}; m1[c] += (s - m1[c]) * (0.55f - 0.42f * Mu);
      s = (m1[c] * bg + fx[c]) * M * 3.9f;
      float a = fabsf(s); if (a > 0.5f) s = copysignf(0.5f + 0.4f * tanhf((a - 0.5f) / 0.4f), s);   // rounds off only the loudest peaks
      out[i * 2 + c] = (int16_t)(s * 32000.f);
    }
  }
}

static bool openDevice() {
  SDL_AudioSpec want{}, have{};
  want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = cb;
  sDev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (sDev) SDL_PauseAudioDevice(sDev, 0);
  return sDev != 0;
}
bool audioInit() { return SDL_InitSubSystem(SDL_INIT_AUDIO) == 0 && openDevice(); }
void audioShutdown() { if (sDev) SDL_CloseAudioDevice(sDev); sDev = 0; }
// headphones switched off or unplugged: move to whatever the computer plays through now
void audioCheck() {
  static Uint32 last = 0; Uint32 now = SDL_GetTicks();
  if (now - last < 2000 || !SDL_WasInit(SDL_INIT_AUDIO)) return;
  last = now;
  if (sDev && SDL_GetAudioDeviceStatus(sDev) != SDL_AUDIO_STOPPED) return;
  if (sDev) SDL_CloseAudioDevice(sDev);
  if (openDevice()) printf("audio: device reopened\n");
}
void audioSet(const AudioParams& p) { if (sDev) SDL_LockAudioDevice(sDev); sTarget = p; if (sDev) SDL_UnlockAudioDevice(sDev); }
void audioBoom(float v) { if (sDev) SDL_LockAudioDevice(sDev); if (v > sBoomNew) sBoomNew = v; if (sDev) SDL_UnlockAudioDevice(sDev); }
void audioThud(float v) { if (sDev) SDL_LockAudioDevice(sDev); if (v > sThudNew) sThudNew = v; if (sDev) SDL_UnlockAudioDevice(sDev); }
