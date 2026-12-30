#pragma once
#include "sim.h"
#include "gfx.h"

struct Camera { V3 pos; Q q; float fov = 62.f * DEG; };
extern Camera gCam;
extern float gLookYaw, gLookPitch;
extern float gOrbitYaw, gOrbitPitch, gOrbitDist;

void renderInit();
void updateCamera(float dt, bool menuOrbit, float time);
void renderScene(float time, int W, int H);
bool projectToScreen(V3 world, float& x, float& y, int W, int H);
bool projectDir(V3 dir, float& x, float& y, int W, int H);

const int NUM_VIEWS = 7;
extern const char* gViewNames[NUM_VIEWS];
