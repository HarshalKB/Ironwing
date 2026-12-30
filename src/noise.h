// Value noise shared by the island and canyon builders
#pragma once
#include "m3d.h"
#include <functional>
float vnoise(float x, float y, uint32_t seed);
float fbm(float x, float y, int oct, uint32_t seed);
float ridged(float x, float y, int oct, uint32_t seed);
void parallelFor(int n, const std::function<void(int, int)>& fn);
