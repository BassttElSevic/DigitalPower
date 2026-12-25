#include "board_tests.h"
#include "lcd.h"
#include "orbit.h"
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
bool LCD_DrawDigit(unsigned x, unsigned y, char ch, uint32_t fg, uint32_t bg)
{
    unsigned i = lcd_calls - 2;
    assert(i < 4 && x == 80 + i*40 && y == 21 && ch == "7789"[i]);
    assert(fg == COLOR_WHITE && bg == COLOR_BLACK);
    ++lcd_calls;
    return true;
}
bool LCD_DrawStringScaled(unsigned x, unsigned y, const char *text, uint32_t fg, uint32_t bg,
                          unsigned scale)
{
    assert(lcd_calls == 6 && x == 88 && y == 94 && scale == 2 && !strcmp(text, "DigitalPower"));
    assert(fg == COLOR_WHITE && bg == COLOR_BLACK);
    ++lcd_calls;
    return true;
}
bool LCD_FillRect(unsigned x, unsigned y, unsigned w, unsigned h, uint32_t color)
{
    static const uint32_t bars[] = { COLOR_RED, COLOR_GREEN, COLOR_BLUE };
    unsigned i = lcd_calls - 7;
    assert(i < 3 && color == bars[i]);
    assert(x == 88 + 48*i && y == 125 && w == 48 && h == 10);
    ++lcd_calls;
    return true;
}

/* Only the host keeps whole frames. The device supplies one row per call. */
static uint16_t image[LCD_HEIGHT][LCD_WIDTH];
static unsigned first;
bool LCD_Render(unsigned x, unsigned y, unsigned w, unsigned h, LCD_RowFn draw, void *ctx)
{
    assert(x == 0 && w == LCD_WIDTH && y+h == LCD_HEIGHT);
    first = y;
    if (fail) return false;
    for (; y < LCD_HEIGHT; ++y) draw(image[y], 0, y, LCD_WIDTH, ctx);
    return true;
}

static void preview(unsigned phase)
{
    char path[48];
    snprintf(path, sizeof path, "build/orbit-%02u.ppm", phase);
    FILE *out = fopen(path, "wb");
    assert(out);
    fprintf(out, "P6\n%u %u\n255\n", LCD_WIDTH, LCD_HEIGHT);
    for (unsigned y = 0; y < LCD_HEIGHT; ++y) {
        for (unsigned x = 0; x < LCD_WIDTH; ++x) {
            unsigned c = image[y][x];
            fputc((c >> 11)*255/31, out);
            fputc(((c >> 5)&63)*255/63, out);
            fputc((c&31)*255/31, out);
        }
    }
    assert(!fclose(out));
}

static void test_art(bool save)
{
    assert(!BoardTest_LCD() && lcd_calls == 1);
    lcd_calls = 0;
    lcd_present = true;
    assert(BoardTest_LCD() && lcd_calls == 10);
    static uint16_t previous[LCD_HEIGHT][LCD_WIDTH];
    const size_t sky = ORBIT_HORIZON * sizeof image[0];
    PanelState state = PANEL_INITIAL_STATE;
    for (unsigned pos = 0; pos < PANEL_HUES; ++pos) {
        assert(state.hue == pos);
        assert(BoardTest_Art(state.hue, 2*pos) == ART_SCENE && first == 0);
        assert(memcmp(previous, image, sky));
        if (save) preview(pos);
        memcpy(previous, image, sizeof image);
        assert(BoardTest_Art(state.hue, 2*pos+1) == ART_LAKE && first == ORBIT_HORIZON);
        assert(!memcmp(previous, image, sky));
        assert(memcmp(previous, image, sizeof image));
        memcpy(previous, image, sizeof image);
        assert(Orbit_Draw(pos, 2*pos+1, true) && !memcmp(previous, image, sizeof image));
        Panel_Apply(&state, (InputEvent_t){ .delta = 1 });
    }
    fail = true;
    assert(!BoardTest_Art(0, 60));
    fail = false;
    assert(BoardTest_Art(0, 61) && first == 0);
    puts("PASS: LCD smoke screen, 30 orbit views, partial lake updates, failed frame retry");
}

int main(int argc, char **argv)
{
    test_art(argc == 2 && !strcmp(argv[1], "--preview"));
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
