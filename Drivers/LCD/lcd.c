#include "lcd.h"
#include "lcd_spi.h"

_Static_assert(LCD_MADCTL == 0x70 || LCD_MADCTL == 0xa0, "Use a landscape orientation");

static bool ready;
static uint16_t block[LCD_WIDTH];

static bool command(uint8_t reg, const uint8_t *args, size_t count)
{
    return LCD_BusWrite(false, &reg, 1) && (!count || LCD_BusWrite(true, args, count));
}

bool LCD_Init(void)
{
    /* TB147-01-08-B vendor demo TFT-147-HSD-ST7789-4WSPI-STM32/User/main.c,
     * modes 2 and 3. Store each command as register, length, then parameters. */
    static const uint8_t setup[] = {
        0x36, 1, LCD_MADCTL,  0x3a, 1, 0x05,
        0xb2, 5, 12,12,0,0x33,0x33,  0xb7, 1, 0x35,
        0xbb, 1, 0x35,  0xc0, 1, 0x2c,  0xc2, 1, 1,
        0xc3, 1, 0x13,  0xc4, 1, 0x20,  0xc6, 1, 0x0f,
        0xd0, 2, 0xa4,0xa1,  0xd6, 1, 0xa1,
        0xe0, 14, 0xf0,0,4,4,4,5,0x29,0x33,0x3e,0x38,0x12,0x12,0x28,0x30,
        0xe1, 14, 0xf0,7,10,13,11,7,0x28,0x33,0x3e,0x36,0x14,0x14,0x29,0x32,
        0x21, 0,  0x29, 0
    };
    ready = false;
    LCD_BusInit();
    if (!command(0x11, NULL, 0)) return false;
    LCD_WaitMs(120);
    for (unsigned i = 0; i < sizeof setup; ) {
        unsigned count = setup[i+1];
        if (!command(setup[i], &setup[i+2], count)) return false;
        i += 2 + count;
    }
    ready = true;
    return true;
}

static bool window(unsigned x, unsigned y, unsigned w, unsigned h)
{
    if (!ready || !w || !h || x >= LCD_WIDTH || y >= LCD_HEIGHT ||
        w > LCD_WIDTH-x || h > LCD_HEIGHT-y) return false;
    /* MADCTL.MV moves the panel's 34-column offset to logical Y. */
    y += 34;
    unsigned last = x + w - 1;
    const uint8_t cols[] = {x >> 8, x, last >> 8, last};
    const uint8_t rows[] = {0, y, 0, y+h-1};
    return command(0x2a, cols, 4) && command(0x2b, rows, 4) && command(0x2c, NULL, 0);
}

bool LCD_FillRect(unsigned x, unsigned y, unsigned w, unsigned h, uint32_t color)
{
    if (!window(x, y, w, h)) return false;
    block[0] = LCD_RGB565(color);
    return LCD_BusPixels(block, w*h, true);
}

bool LCD_Render(unsigned x, unsigned y, unsigned w, unsigned h, LCD_RowFn render, void *ctx)
{
    if (!render || !window(x, y, w, h)) return false;
    unsigned rows = LCD_WIDTH / w;
    while (h) {
        if (rows > h) rows = h;
        for (unsigned i = 0; i < rows; ++i)
            render(block + i*w, x, y++, w, ctx);
        if (!LCD_BusPixels(block, rows*w, false)) return false;
        h -= rows;
    }
    return true;
}

bool LCD_Clear(uint32_t color)
{
    return LCD_FillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, color);
}

bool LCD_DrawPixel(unsigned x, unsigned y, uint32_t color)
{
    return LCD_FillRect(x, y, 1, 1, color);
}

bool LCD_DrawLine(unsigned x0, unsigned y0, unsigned x1, unsigned y1, uint32_t color)
{
    if (x0 >= LCD_WIDTH || x1 >= LCD_WIDTH || y0 >= LCD_HEIGHT || y1 >= LCD_HEIGHT)
        return false;
    int dx = x1 > x0 ? x1-x0 : x0-x1;
    int dy = y1 > y0 ? y1-y0 : y0-y1;
    if (!dy) return LCD_FillRect(x1 < x0 ? x1 : x0, y0, dx+1, 1, color);
    if (!dx) return LCD_FillRect(x0, y1 < y0 ? y1 : y0, 1, dy+1, color);
    int sx = x1 > x0 ? 1 : -1, sy = y1 > y0 ? 1 : -1, err = dx - dy;
    for (;;) {
        if (!LCD_DrawPixel(x0, y0, color)) return false;
        if (x0 == x1 && y0 == y1) return true;
        int twice = err * 2;
        if (twice > -dy) { err -= dy; x0 += sx; }
        if (twice <  dx) { err += dx; y0 += sy; }
    }
}

/* Five bits per row, left to right. Last column/row are spacing. */
static const uint8_t *glyph(char c)
{
    static const uint8_t font['Z' - ' ' + 1][7] = {
        ['0'-' ']={14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2},
        {31,16,16,30,1,1,30}, {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14},
        ['A'-' ']={14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
        {15,16,16,16,16,16,15}, {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31},
        {31,16,16,30,16,16,16}, {15,16,16,23,17,17,15}, {17,17,17,31,17,17,17},
        {14,4,4,4,4,4,14}, {7,2,2,2,2,18,12}, {17,18,20,24,20,18,17},
        {16,16,16,16,16,16,31}, {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
        {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13},
        {30,17,17,30,20,18,17}, {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10},
        {17,17,10,4,10,17,17}, {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
        ['?'-' ']={14,17,1,2,4,0,4}, ['.'-' ']={0,0,0,0,0,6,6},
        ['+'-' ']={0,4,4,31,4,4,0}, ['-'-' ']={0,0,0,31,0,0,0},
        ['/'-' ']={1,1,2,4,8,16,16}, [':'-' ']={0,6,6,0,6,6,0},
        ['%'-' ']={25,25,2,4,8,19,19}, ['='-' ']={0,0,31,0,31,0,0}
    };
    if (c >= 'a' && c <= 'z') c -= 'a'-'A';
    if (c == ' ') return font[0];
    if (c < ' ' || c > 'Z') return font['?'-' '];
    const uint8_t *rows = font[c-' '];
    for (unsigned i = 0; i < 7; ++i)
        if (rows[i]) return rows;
    return font['?'-' '];
}

typedef struct {
    const char *text;
    unsigned top, scale;
    uint16_t ink, paper;
} Text;

static void draw_text_row(uint16_t *dst, unsigned x, unsigned y, unsigned count, void *ctx)
{
    (void)x;
    const Text *t = ctx;
    unsigned row = (y - t->top) / t->scale;
    unsigned pos = 0;
    for (const char *p = t->text; pos < count; ++p) {
        unsigned bits = row < 7 ? glyph(*p)[row] : 0;
        for (unsigned col = 0; col < 6; ++col) {
            uint16_t color = bits & (16U >> col) ? t->ink : t->paper;
            for (unsigned i = 0; i < t->scale; ++i) dst[pos++] = color;
        }
    }
}

bool LCD_DrawStringScaled(unsigned x, unsigned y, const char *text, uint32_t fg, uint32_t bg,
                          unsigned scale)
{
    if (!text || !scale || scale > LCD_HEIGHT/8) return false;
    unsigned w = 0;
    for (const char *p = text; *p; ++p) {
        w += 6 * scale;
        if (w > LCD_WIDTH) return false;
    }
    Text t = {text, y, scale, LCD_RGB565(fg), LCD_RGB565(bg)};
    return LCD_Render(x, y, w, 8 * scale, draw_text_row, &t);
}

bool LCD_DrawString(unsigned x, unsigned y, const char *text, uint32_t fg, uint32_t bg)
{
    return LCD_DrawStringScaled(x, y, text, fg, bg, 1);
}
