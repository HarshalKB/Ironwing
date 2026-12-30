// Post-processing: HDR scene target (dynamic resolution), bloom, tonemap, FXAA
#pragma once
#include "gfx.h"

struct PostParams {
  float exposure = 1.0f;
  float bloom = 0.35f;
  float vignette = 0.35f;
  float gBlack = 0.f;   // 0..1 darken from the edges (high G)
  float hurt = 0.f;     // red flash
  float flash = 0.f;    // white flash (explosions)
  float night = 0.f;
  float time = 0.f;
  bool bloomOn = true;
  bool fxaa = true;
};

struct Post {
  RT scene, bloomA, bloomB, ldr;
  Shader shBright, shBlur, shComp, shFxaa;
  int outW = 0, outH = 0, rw = 0, rh = 0;
  float scale = 1.f;
  void init();
  void resize(int outW, int outH, float scale);
  void beginScene();
  void endScene(const PostParams& pp);
};
extern Post gPost;
