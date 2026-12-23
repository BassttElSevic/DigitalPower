#pragma once
#include "input.h"
#include "led_effect.h"

/* Demo mappings have no power-control side effects. */
typedef struct {
    LED_Effect effect;
    unsigned brightness;
    bool enabled;
} PanelState;

void Panel_Apply(PanelState *s, InputEvent_t e);
