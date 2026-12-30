#pragma once
struct AudioParams {
  float jet = 0, ab = 0, rotor = 0, wind = 0, stall = 0, pullup = 0, gear = 0, missile = 0, laser = 0, master = 0.8f, muffle = 0;
};
bool audioInit();
void audioCheck();             // every frame: recovers when the headphones or speakers change
void audioShutdown();
void audioSet(const AudioParams& p);
void audioBoom(float vol);    // explosion / crash
void audioThud(float vol);    // touchdown
