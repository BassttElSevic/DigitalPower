#include "board_tests.h"
#include "lcd.h"
#include <string.h>
#include "led.h"
#include "ws2812b.h"
#include <assert.h>
#include <stdio.h>

static uint32_t color;
static unsigned writes;
static bool fail, check_all = true;

void WS2812_Init(void) {}
bool WS2812_Send(const uint32_t rgb[LED_COUNT])
{
    ++writes;
    if (fail) return false;
    color = rgb[0];
    if (check_all) assert(color == rgb[1] && color == rgb[2]);
    return true;
}

/* Verify the optional test page without asserting any SPI pins. */
static unsigned lcd_calls;
static bool lcd_present;
bool LCD_Init(void) { ++lcd_calls; return lcd_present; }
bool LCD_Clear(uint32_t color)
{
    assert(lcd_calls == 1 && color == COLOR_BLACK);
    ++lcd_calls;
    return true;
}
bool LCD_DrawString(unsigned x, unsigned y, const char *text, uint32_t fg, uint32_t bg)
{
    assert(lcd_calls == 2 && x == 8 && y == 12 && !strcmp(text, "DigitalPower"));
    assert(fg == COLOR_WHITE && bg == COLOR_BLACK);
    ++lcd_calls;
    return true;
}
bool LCD_FillRect(unsigned x, unsigned y, unsigned w, unsigned h, uint32_t color)
{
    static const uint32_t bars[] = { COLOR_PINK, COLOR_PURPLE, COLOR_BLUE };
    unsigned i = lcd_calls - 3;
    assert(i < 3 && color == bars[i]);
    assert(x == 8 + 52*i && y == 40 && w == 52 && h == 24);
    ++lcd_calls;
    return true;
}

int main(void)
{
    PanelState state = PANEL_INITIAL_STATE, shown = {0};
    LED_Init();
    assert(Panel_Show(&shown, state) && color == 0x3c0000);
    assert(Panel_Show(&shown, state) && writes == 1);

    const uint32_t vertices[] = {0x3c0000,0x3c3c00,0x003c00,0x003c3c,0x00003c,0x3c003c};
    for (int dir = 1; dir >= -1; dir -= 2) {
        for (unsigned n = 1; n <= 30; ++n) {
            Panel_Apply(&state, (InputEvent_t){ .delta = dir });
            assert(state.hue == (unsigned)(30 + dir * (int)n) % 30);
            uint32_t previous = color;
            assert(Panel_Show(&shown, state) && color != previous);
            if (!(state.hue % 5)) assert(color == vertices[state.hue / 5]);
        }
        assert(color == 0x3c0000);
    }
    for (unsigned i = 0; i < 30; ++i)
        for (unsigned j = 0; j < i; ++j)
            assert(Panel_Color(i) != Panel_Color(j));

    for (unsigned i = 0; i < 3; ++i) {
        Panel_Apply(&state, (InputEvent_t){ .pressed = 1U << i });
        check_all = false;
        assert(!state.manual && state.effect == (LED_Effect)i);
        assert(Panel_Show(&shown, state));
        Panel_Apply(&state, (InputEvent_t){ .delta = 1 });
        check_all = true;
        assert(state.manual && Panel_Show(&shown, state));
        assert(color == Panel_Color(i+1));
    }
    Panel_Apply(&state, (InputEvent_t){ .pressed = INPUT_ENCODER });
    assert(Panel_Show(&shown, state) && !color);
    Panel_Apply(&state, (InputEvent_t){ .delta = -1 });
    assert(Panel_Show(&shown, state) && !color);
    Panel_Apply(&state, (InputEvent_t){ .pressed = INPUT_ENCODER });
    fail = true;
    assert(!Panel_Show(&shown, state));
    fail = false;
    assert(Panel_Show(&shown, state) && color == Panel_Color(2));
    puts("PASS: 30 colors, both directions, animation override, on/off, DMA retry");
}
