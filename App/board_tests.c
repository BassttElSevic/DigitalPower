/* Board exercises. No RTOS scheduling, pin setup or power commands here. */
#include "board_tests.h"
#include "colors.h"
#include "led.h"
#include "lcd.h"

/* SW3/SW5/SW6 select effects. SW4 selects a solid hue or toggles the LEDs. */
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

/* Optional LCD smoke test, called only by the display task. */
bool BoardTest_LCD(void)
{
    return LCD_Init() && LCD_Clear(COLOR_BLACK) &&
           LCD_DrawString(8, 12, "DigitalPower", COLOR_WHITE, COLOR_BLACK) &&
           LCD_FillRect(8, 40, 52, 24, COLOR_PINK) &&
           LCD_FillRect(60, 40, 52, 24, COLOR_PURPLE) &&
           LCD_FillRect(112, 40, 52, 24, COLOR_BLUE);
}
