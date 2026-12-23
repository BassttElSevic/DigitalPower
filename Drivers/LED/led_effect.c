#include "led_effect.h"
#include "led.h"

enum { FADE = 200, CYCLE = 3 * FADE };
static const uint8_t pride[3][3] = { {80, 0, 22}, {42, 7, 39}, {0, 4, 56} };
static LED_Effect current;
static unsigned frame;
static bool active;

bool LED_EffectStart(LED_Effect effect)
{
    if ((unsigned)effect > EFFECT_RAINBOW) return false;
    current = effect;
    frame = 0;
    active = true;
    return true;
}

void LED_EffectStop(void)
{
    active = false;
}

/* Cubic smoothstep. The pre-dimmed palette and integer rounding match ws-pride. */
static uint32_t fade(const uint8_t from[3], const uint8_t to[3], unsigned t)
{
    const unsigned scale = FADE * FADE * FADE;
    const unsigned w = t * t * (3U * FADE - 2U * t);
    uint32_t color = 0;
    for (unsigned i = 0; i < 3; ++i) {
        unsigned value = (from[i] * (scale - w) + to[i] * w + scale / 2U) / scale;
        color = (color << 8) | value;
    }
    return color;
}

static uint32_t rainbow(unsigned phase)
{
    unsigned up = (phase % 100U) * 64U / 100U;
    unsigned down = 64U - up;
    switch (phase / 100U) {
    case 0: return LED_RGB(64, up, 0);
    case 1: return LED_RGB(down, 64, 0);
    case 2: return LED_RGB(0, 64, up);
    case 3: return LED_RGB(0, down, 64);
    case 4: return LED_RGB(up, 0, 64);
    default: return LED_RGB(64, 0, down);
    }
}

bool LED_EffectTick(void)
{
    if (!active) return true;
    unsigned cycle = CYCLE;
    switch (current) {
    case EFFECT_PRIDE:
        for (unsigned i = 0; i < LED_COUNT; ++i) {
            unsigned a = (i + frame / FADE) % 3;
            LED_SetColor(i, fade(pride[a], pride[(a + 1) % 3], frame % FADE));
        }
        break;
    case EFFECT_BREATH: {
        static const uint8_t black[3] = {0};
        cycle = 2 * FADE;
        LED_SetAll(fade(black, pride[0], frame < FADE ? frame : cycle - frame));
        break;
    }
    case EFFECT_RAINBOW:
        for (unsigned i = 0; i < LED_COUNT; ++i)
            LED_SetColor(i, rainbow((frame + i * CYCLE / LED_COUNT) % CYCLE));
        break;
    }
    frame = (frame + 1U) % cycle;
    return LED_Show();
}
