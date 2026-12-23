#pragma once
#include "input.h"
#include "led_effect.h"

enum { PANEL_HUES = 30, PANEL_MANUAL = 3 };
typedef struct {
    LED_Effect effect;
    unsigned hue;
    bool manual;
    bool enabled;
} PanelState;

#define PANEL_INITIAL_STATE { .effect = EFFECT_PRIDE, .hue = 0, .manual = true, .enabled = true }

void Panel_Apply(PanelState *s, InputEvent_t e);
uint32_t Panel_Color(unsigned hue);
bool Panel_Show(PanelState *shown, PanelState next);
