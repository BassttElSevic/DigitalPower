#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { ORBIT_STEPS = 30, ORBIT_HORIZON = 116 };
/* Redraw the sky after a change of dial position. Only the lake moves at rest. */
bool Orbit_Draw(unsigned detent, uint32_t frame, bool whole);
