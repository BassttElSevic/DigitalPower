#include "panel.h"

void Panel_Apply(PanelState *s, InputEvent_t e)
{
    if (e.pressed & INPUT_KEY1) s->effect = EFFECT_PRIDE;
    else if (e.pressed & INPUT_KEY2) s->effect = EFFECT_BREATH;
    else if (e.pressed & INPUT_KEY3) s->effect = EFFECT_RAINBOW;
    if (e.pressed & INPUT_ENCODER) s->enabled = !s->enabled;
    int level = (int)s->brightness + 5 * e.delta;
    s->brightness = level < 0 ? 0 : level > 100 ? 100 : (unsigned)level;
}
