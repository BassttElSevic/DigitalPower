#include "board_tests.h"
#include "lcd.h"
#include "iris.h"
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

/* Keep the simulated panel across differential updates. A second destination
 * gets a fresh, independent full redraw of the same state for comparison. */
enum { AREA = LCD_WIDTH * LCD_HEIGHT };
typedef uint16_t Frame[LCD_HEIGHT][LCD_WIDTH];
static Frame image, reference;
static bool full_render;
static unsigned sent, windows;
static uint8_t covered[LCD_HEIGHT][LCD_WIDTH];

static void begin_frame(bool full)
{
    sent = windows = 0;
    full_render = full;
    memset(covered, 0, sizeof covered);
}

static void check_coverage(void)
{
    assert(sent == AREA);
    for (unsigned y = 0; y < LCD_HEIGHT; ++y)
        for (unsigned x = 0; x < LCD_WIDTH; ++x) assert(covered[y][x]);
}

bool LCD_Render(unsigned x, unsigned y, unsigned w, unsigned h, LCD_RowFn draw, void *ctx)
{
    assert(draw && x < LCD_WIDTH && w && w <= LCD_WIDTH - x);
    assert(y < LCD_HEIGHT && h && h <= LCD_HEIGHT - y);
    ++windows;
    for (unsigned i = y; i < y+h; ++i) {
        /* The callback receives absolute coordinates but a local output span. */
        uint16_t line[LCD_WIDTH + 2];
        memset(line, full_render ? 0xff : 0, sizeof line);
        line[0] = 0x1234;
        line[w+1] = 0xabcd;
        draw(line+1, x, i, w, ctx);
        assert(line[0] == 0x1234 && line[w+1] == 0xabcd);
        memcpy(&(full_render ? reference : image)[i][x], line+1, w * sizeof *line);
        memset(&covered[i][x], 1, w);
        sent += w;
        if (fail) return false; /* SPI error after some pixels reached the panel. */
    }
    return true;
}

static void preview(unsigned phase)
{
    char path[48];
    snprintf(path, sizeof path, "build/iris-%02u.ppm", phase);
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

typedef struct { unsigned frames, total, peak, windows; } Traffic;

/* No traffic sample is taken on the initial draw or after a bus failure. */
static void check_frame(IrisState *state, unsigned pos, uint32_t frame, Traffic *traffic)
{
    begin_frame(false);
    assert(Iris_Draw(state, pos, frame));
    assert(state->valid && state->pixels == sent);
    if (traffic) {
        if (sent >= AREA)
            fprintf(stderr, "Iris detent %u frame %lu sent %u pixels\n",
                    pos, (unsigned long)frame, sent);
        assert(sent < AREA);
        ++traffic->frames;
        traffic->total += sent;
        traffic->windows += windows;
        if (sent > traffic->peak) traffic->peak = sent;
    } else {
        check_coverage();
    }

    begin_frame(true);
    assert(Iris_Redraw(state));
    check_coverage();
    assert(!memcmp(image, reference, sizeof image));
}

static unsigned move_to(IrisState *state, unsigned pos, Traffic *moving)
{
    static Frame before;
    unsigned steps = 0;
    while (!Iris_AtTarget(state, pos)) {
        assert(steps < 8);
        memcpy(before, image, sizeof before);
        unsigned start = state->position;
        check_frame(state, pos, 0, moving);
        assert(state->position != start && memcmp(before, image, sizeof image));
        ++steps;
    }
    return steps;
}

static void report(const char *name, Traffic sample)
{
    assert(sample.frames && sample.total);
    printf("Iris %s: %u frames, mean %.1f, max %u / %u pixels, mean %.1f windows\n",
           name, sample.frames, (double)sample.total/sample.frames, sample.peak, AREA,
           (double)sample.windows/sample.frames);
}

static void test_art(bool save)
{
    assert(!BoardTest_LCD() && lcd_calls == 1);
    lcd_calls = 0;
    lcd_present = true;
    assert(BoardTest_LCD() && lcd_calls == 10);

    IrisState state = {0};
    Traffic moving = {0}, idle = {0};
    check_frame(&state, 0, 0, NULL);
    assert(Iris_AtTarget(&state, 0));
    /* Freeze animation time for reproducible preview files and dial checks. */
    if (save) preview(0);
    unsigned adjacent = 0;
    for (unsigned pos = 1; pos < PANEL_HUES; ++pos) {
        adjacent = move_to(&state, pos, &moving);
        assert(adjacent > 1);
        if (save) preview(pos);
    }
    /* Both seam crossings take as many steps as a single adjacent click. */
    assert(move_to(&state, 0, &moving) == adjacent);
    assert(move_to(&state, 29, &moving) == adjacent);
    assert(move_to(&state, 0, &moving) == adjacent);
    assert(move_to(&state, 12, &moving) > 1);
    assert(move_to(&state, 0, &moving) > 1);
    begin_frame(false);
    assert(Iris_Draw(&state, 0, 0) && !sent && !state.pixels);

    /* Change the requested position on every frame, then let it settle. */
    for (unsigned t = 1; t <= 60; ++t)
        check_frame(&state, t <= 30 ? t%30 : (60-t)%30, t, &moving);
    unsigned t = 61;
    while (!Iris_AtTarget(&state, 0)) {
        assert(t < 69);
        check_frame(&state, 0, t++, &moving);
    }
    for (unsigned i = 0; i < 64; ++i) check_frame(&state, 0, t++, &idle);
    report("moving", moving);
    report("idle", idle);

    begin_frame(false);
    fail = true;
    assert(!Iris_Draw(&state, 1, t) && !state.valid && sent);
    fail = false;
    check_frame(&state, 1, t, NULL);

    begin_frame(false);
    assert(BoardTest_Art(0, 0) == ART_SCENE && BoardTest_Pixels() == sent);
    check_coverage();
    begin_frame(false);
    assert(BoardTest_Art(29, 1) == ART_FLOW && sent && sent < AREA);
    assert(BoardTest_Pixels() == sent);
    begin_frame(false);
    fail = true;
    assert(BoardTest_Art(12, 2) == ART_ERROR && sent);
    fail = false;
    begin_frame(false);
    assert(BoardTest_Art(12, 3) == ART_SCENE && BoardTest_Pixels() == sent);
    check_coverage();
    puts("PASS: LCD smoke screen, 30 detents, differential frames vs full RGB565, retry");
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
