#include "panel.h"
#include "led.h"

/* Only acknowledge a frame after DMA success so the next tick retries a failed write. */
bool Panel_Show(PanelState *shown, PanelState next)
{
    if (!next.enabled) {
        if (shown->enabled) {
            LED_EffectStop();
            if (!LED_Off()) return false;
        }
    } else if (next.manual) {
        if (!shown->enabled || !shown->manual || shown->hue != next.hue) {
            LED_EffectStop();
            LED_SetAll(Panel_Color(next.hue));
            if (!LED_Show()) return false;
        }
    } else {
        if (!shown->enabled || shown->manual || shown->effect != next.effect)
            if (!LED_EffectStart(next.effect)) return false;
        if (!LED_EffectTick()) return false;
    }
    *shown = next;
    return true;
}
