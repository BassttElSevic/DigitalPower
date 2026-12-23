#pragma once
#include <stdbool.h>

typedef enum {
    EFFECT_PRIDE,   /* original pink, purple and blue, 6 s per cycle */
    EFFECT_BREATH,  /* pink, 4 s per cycle */
    EFFECT_RAINBOW  /* hue wheel, 6 s per cycle */
} LED_Effect;

enum { LED_EFFECT_PERIOD_MS = 10 };
bool LED_EffectStart(LED_Effect effect);
void LED_EffectStop(void); /* hold last frame for manual control */
bool LED_EffectTick(void); /* call every LED_EFFECT_PERIOD_MS in the LED task */
