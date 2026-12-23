#include "panel.h"
#include "colors.h"

void Panel_Apply(PanelState *s, InputEvent_t e)
{
    if (e.pressed & INPUT_ENCODER) s->enabled = !s->enabled;
    if (e.delta) {
        /* A detent takes control from the animation, keeping the last selected hue. */
        s->manual = true;
        s->hue = ((int)s->hue + PANEL_HUES + e.delta) % PANEL_HUES;
    } else if (e.pressed & (INPUT_KEY1 | INPUT_KEY2 | INPUT_KEY3)) {
        s->manual = false;
        if (e.pressed & INPUT_KEY1) s->effect = EFFECT_PRIDE;
        else if (e.pressed & INPUT_KEY2) s->effect = EFFECT_BREATH;
        else s->effect = EFFECT_RAINBOW;
    }
}

uint32_t Panel_Color(unsigned hue)
{
    /* Six RGB edges, five detents each. Peak drive matches the dimmed effects. */
    enum { EDGE = PANEL_HUES / 6, PEAK = 60 };
    static const uint32_t vertices[] = {
        COLOR_RED, COLOR_YELLOW, COLOR_GREEN, COLOR_CYAN, COLOR_BLUE, COLOR_MAGENTA, COLOR_RED
    };
    hue %= PANEL_HUES;
    unsigned edge = hue / EDGE, offset = hue % EDGE;
    uint32_t rgb = 0;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        unsigned from = (vertices[edge] >> shift) & 255U;
        unsigned to = (vertices[edge + 1] >> shift) & 255U;
        unsigned channel = (from * (EDGE - offset) + to * offset) * PEAK / (EDGE * 255U);
        rgb |= channel << shift;
    }
    return rgb;
}
