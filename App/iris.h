#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { IRIS_STEPS = 30 };
/* Zero-initialize once. No retained framebuffer; the previous shape is
 * reconstructed from just the position and time of the last success. */
typedef struct {
    unsigned position;
    uint32_t frame, pixels;
    bool valid;
} IrisState;

bool Iris_Draw(IrisState *state, unsigned detent, uint32_t frame);
bool Iris_AtTarget(const IrisState *state, unsigned detent);
bool Iris_Redraw(const IrisState *state);
