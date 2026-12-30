#pragma once
#include "sim.h"

void drawHUD(int W, int H, float time);
void drawMap(int W, int H);
void buildMapTexture();
void drawMenuBackdrop(int W, int H);
void drawWrapped(const std::string& s, float x, float y, float w, float size, uint32_t col);
float wrappedHeight(const std::string& s, float w, float size);
const char* fmtSpeed(float ms, char* buf);
