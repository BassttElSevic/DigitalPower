#include <assert.h>
#include <stdio.h>
#include "panel.h"

int main(void)
{
    PanelState s = { EFFECT_PRIDE, 100, true };
    Panel_Apply(&s, (InputEvent_t){ .pressed = INPUT_KEY2 });
    assert(s.effect == EFFECT_BREATH);
    Panel_Apply(&s, (InputEvent_t){ .pressed = INPUT_KEY3, .delta = 1 });
    assert(s.effect == EFFECT_RAINBOW && s.brightness == 100);
    Panel_Apply(&s, (InputEvent_t){ .pressed = INPUT_ENCODER, .delta = -1 });
    assert(!s.enabled && s.brightness == 95);
    Panel_Apply(&s, (InputEvent_t){ .held = INPUT_ENCODER, .pressed = INPUT_KEY1 });
    assert(!s.enabled && s.effect == EFFECT_PRIDE);
    for (int i = 0; i < 30; ++i)
        Panel_Apply(&s, (InputEvent_t){ .delta = -1 });
    assert(s.brightness == 0);
    Panel_Apply(&s, (InputEvent_t){ .pressed = INPUT_ENCODER, .delta = 1 });
    assert(s.enabled && s.brightness == 5);
    puts("PASS: panel controls");
}
