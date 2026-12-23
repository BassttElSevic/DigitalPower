#include "lcd.h"
#include "lcd_spi.h"

static bool ready;

static bool command(uint8_t reg, const uint8_t *args, size_t count)
{
    return LCD_BusWrite(false, &reg, 1) && (!count || LCD_BusWrite(true, args, count));
}

bool LCD_Init(void)
{
    /* Portrait orientation and panel-specific tuning: TB147-01-08-B
     * vendor demo TFT-147-HSD-ST7789-4WSPI-STM32/User/main.c, mode 1. */
    static const struct {
        uint8_t reg, count, bytes[14];
    } setup[] = {
        {0x36, 1, {0xc0}}, {0x3a, 1, {0x05}},
        {0xb2, 5, {12,12,0,0x33,0x33}}, {0xb7, 1, {0x35}},
        {0xbb, 1, {0x35}}, {0xc0, 1, {0x2c}}, {0xc2, 1, {1}},
        {0xc3, 1, {0x13}}, {0xc4, 1, {0x20}}, {0xc6, 1, {0x0f}},
        {0xd0, 2, {0xa4,0xa1}}, {0xd6, 1, {0xa1}},
        {0xe0, 14, {0xf0,0,4,4,4,5,0x29,0x33,0x3e,0x38,0x12,0x12,0x28,0x30}},
        {0xe1, 14, {0xf0,7,10,13,11,7,0x28,0x33,0x3e,0x36,0x14,0x14,0x29,0x32}},
        {0x21, 0, {0}}, {0x29, 0, {0}}
    };
    ready = false;
    LCD_BusInit();
    if (!command(0x11, NULL, 0)) return false;
    LCD_WaitMs(120);
    for (unsigned i = 0; i < sizeof setup / sizeof setup[0]; ++i)
        if (!command(setup[i].reg, setup[i].bytes, setup[i].count)) return false;
    ready = true;
    return true;
}

static bool window(unsigned x, unsigned y, unsigned w, unsigned h)
{
    /* The 172 active columns are centered in the controller's 240 columns. */
    x += 34;
    unsigned last = y + h - 1;
    const uint8_t cols[] = {0, x, 0, x+w-1};
    const uint8_t rows[] = {y >> 8, y, last >> 8, last};
    return command(0x2a, cols, 4) && command(0x2b, rows, 4) && command(0x2c, NULL, 0);
}

static uint16_t rgb565(uint32_t rgb)
{
    return ((rgb >> 8) & 0xf800U) | ((rgb >> 5) & 0x07e0U) | ((rgb >> 3) & 0x001fU);
}

bool LCD_FillRect(unsigned x, unsigned y, unsigned w, unsigned h, uint32_t color)
{
    if (!ready || !w || !h || x >= LCD_WIDTH || y >= LCD_HEIGHT ||
        w > LCD_WIDTH-x || h > LCD_HEIGHT-y || !window(x, y, w, h)) return false;
    uint16_t pixel = rgb565(color);
    uint8_t block[64];
    unsigned remaining = w * h * 2U;
    unsigned count = remaining < sizeof block ? remaining : sizeof block;
    for (unsigned i = 0; i < count; i += 2) {
        block[i] = pixel >> 8;
        block[i+1] = pixel;
    }
    while (remaining) {
        if (remaining < count) count = remaining;
        if (!LCD_BusWrite(true, block, count)) return false;
        remaining -= count;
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

bool LCD_DrawString(unsigned x, unsigned y, const char *text, uint32_t fg, uint32_t bg)
{
    if (!ready || !text || !*text || x >= LCD_WIDTH || y > LCD_HEIGHT-8) return false;
    for (unsigned n = 0; text[n]; ++n)
        if (n >= (LCD_WIDTH-x)/6) return false;
    uint16_t ink = rgb565(fg), paper = rgb565(bg);
    for (; *text; ++text, x += 6) {
        const uint8_t *rows = glyph(*text);
        uint8_t data[6*8*2];
        unsigned i = 0;
        for (unsigned row = 0; row < 8; ++row) {
            for (unsigned col = 0; col < 6; ++col) {
                bool on = row < 7 && col < 5 && (rows[row] & (16U >> col));
                uint16_t pixel = on ? ink : paper;
                data[i++] = pixel >> 8;
                data[i++] = pixel;
            }
        }
        if (!window(x, y, 6, 8) || !LCD_BusWrite(true, data, sizeof data)) return false;
    }
    return true;
}
