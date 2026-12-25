/* Host-only. Simulate the panel's address window and RAMWR auto-increment. */
#include "lcd.h"
#include "lcd_spi.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>

static uint16_t pixels[LCD_HEIGHT][LCD_WIDTH];
static unsigned x0, x1, y0, y1, x, y, written, transfers, fail_on;
static unsigned init_step, windows, fills, blocks;
static enum { COL, COL_DATA, ROW, ROW_DATA, RAMWR, STREAM } phase;
static bool slept, enabled, expect_data;

void LCD_BusInit(void)
{
    slept = enabled = expect_data = false;
    phase = COL;
    init_step = 0;
}

void LCD_WaitMs(unsigned ms) { assert(init_step == 1 && ms >= 120); slept = true; }

static bool transfer(void)
{
    if (++transfers != fail_on) return true;
    phase = COL; /* On retry, require a fresh address window. */
    return false;
}

bool LCD_BusWrite(bool data, const uint8_t *bytes, size_t length)
{
    assert(length && bytes);
    if (!transfer()) return false;
    if (!enabled) {
        static const uint8_t regs[] = {
            0x11, 0x36, 0x3a, 0xb2, 0xb7, 0xbb, 0xc0, 0xc2, 0xc3,
            0xc4, 0xc6, 0xd0, 0xd6, 0xe0, 0xe1, 0x21, 0x29
        };
        static const uint8_t lengths[] = {0,1,1,5,1,1,1,1,1,1,1,2,1,14,14,0,0};
        assert(init_step < sizeof regs && (!init_step || slept));
        assert(data == expect_data);
        if (!data) {
            assert(length == 1 && *bytes == regs[init_step]);
            expect_data = lengths[init_step] != 0;
        } else {
            assert(length == lengths[init_step]);
            if (regs[init_step] == 0x36) assert(*bytes == LCD_MADCTL);
            if (regs[init_step] == 0x3a) assert(*bytes == 0x05);
            expect_data = false;
        }
        if (!expect_data) ++init_step;
        enabled = init_step == sizeof regs;
    } else if (data) {
        assert(length == 4);
        unsigned a = bytes[0] * 256 + bytes[1], b = bytes[2] * 256 + bytes[3];
        assert(a <= b);
        if (phase == COL_DATA) {
            assert(b < 320);
            x0 = a; x1 = b;
            phase = ROW;
        } else {
            assert(phase == ROW_DATA && a >= 34 && b < 206);
            y0 = a-34; y1 = b-34;
            phase = RAMWR;
        }
    } else {
        assert(length == 1);
        if (phase == COL) {
            assert(*bytes == 0x2a);
            phase = COL_DATA;
        } else if (phase == ROW) {
            assert(*bytes == 0x2b);
            phase = ROW_DATA;
        } else {
            assert(phase == RAMWR && *bytes == 0x2c);
            phase = STREAM;
            ++windows;
            x = x0; y = y0;
        }
    }
    return true;
}

bool LCD_BusPixels(const uint16_t *src, size_t count, bool repeat)
{
    assert(phase == STREAM && src && count && count <= UINT16_MAX);
    if (!transfer()) return false;
    unsigned width = x1 - x0 + 1, remaining = width * (y1 - y + 1);
    if (repeat) {
        assert(count == remaining);
        ++fills;
    } else {
        unsigned capacity = (320 / width) * width;
        assert(count == (remaining < capacity ? remaining : capacity));
        ++blocks;
    }
    for (size_t i = 0; i < count; ++i) {
        assert(y <= y1);
        pixels[y][x] = src[repeat ? 0 : i];
        if (++x > x1) { x = x0; ++y; }
        ++written;
    }
    if (y > y1) phase = COL;
    return true;
}

static void pattern(uint16_t *dst, unsigned left, unsigned row, unsigned count, void *ctx)
{
    assert(left == x0 && count == x1 - x0 + 1);
    if (ctx) {
        unsigned *next = ctx;
        assert(row == *next);
        ++*next;
    }
    for (unsigned i = 0; i < count; ++i) dst[i] = row * 320 + left + i;
}

static void test_render(void)
{
    unsigned next = 153, before = windows;
    blocks = written = 0;
    assert(LCD_Render(283, 153, 37, 19, pattern, &next));
    assert(next == 172 && windows == before+1 && blocks == 3 && written == 37*19);
    for (unsigned row = 153; row < 172; ++row)
        for (unsigned col = 283; col < 320; ++col)
            assert(pixels[row][col] == row*320 + col);
    assert(LCD_Render(0, 0, 320, 172, pattern, NULL));
    assert(blocks == 175 && pixels[171][319] == 55039);
    assert(LCD_Render(0, 0, 1, 172, pattern, NULL) && blocks == 176);
}

static void test_text(void)
{
    unsigned before = windows;
    blocks = 0;
    assert(LCD_DrawString(308, 164, "a1", 0xff0000, 0x0000ff));
    assert(windows == before+1 && blocks == 1);
    assert(pixels[164][308] == 31 && pixels[164][309] == 0xf800);
    assert(pixels[171][319] == 31);
    assert(LCD_DrawStringScaled(284, 148, "A1", 0x0000ff, 0xff0000, 3));
    assert(windows == before+2 && blocks == 4);
    for (unsigned row = 0; row < 24; ++row) {
        static const unsigned glyphs[2][8] = {
            {14,17,17,31,17,17,17,0}, {4,12,4,4,4,4,14,0}
        };
        for (unsigned col = 0; col < 36; ++col) {
            unsigned bits = glyphs[col/18][row/3];
            bool on = bits & (16U >> ((col/3)%6));
            assert(pixels[148+row][284+col] == (on ? 31 : 0xf800));
        }
    }
    assert(LCD_DrawString(0, 0, "?\xff ", 0xffffff, 0x00ff00));
    for (unsigned row = 0; row < 8; ++row)
        for (unsigned col = 0; col < 6; ++col) {
            assert(pixels[row][col] == pixels[row][col+6]);
            assert(pixels[row][col+12] == 0x07e0);
        }
}

static void test_digits(void)
{
    for (char digit = '0'; digit <= '9'; ++digit) {
        unsigned before = windows;
        blocks = written = 0;
        assert(LCD_DrawDigit(280,108,digit,0x0000ff,0xff0000));
        assert(windows == before+1 && blocks == 8 && written == 40*64);
        unsigned blue = 0;
        for (unsigned y = 108; y < 172; ++y)
            for (unsigned x = 280; x < 320; ++x) {
                if (pixels[y][x] == 31) ++blue;
                else assert(pixels[y][x] == 0xf800);
            }
        assert(blue && blue < 40*64);
    }
    assert(LCD_DrawDigit(280,108,' ',0,0x00ff00));
    for (unsigned y = 108; y < 172; ++y)
        for (unsigned x = 280; x < 320; ++x) assert(pixels[y][x] == 0x07e0);
    unsigned before = transfers;
    assert(!LCD_DrawDigit(0,0,'x',0,0));
    assert(!LCD_DrawDigit(281,108,'0',0,0) && transfers == before);
    puts("PASS LCD 40x64: one window, 8 blocks, 2560 RGB565 words per digit");
}

int main(void)
{
    assert(LCD_WIDTH == 320 && LCD_HEIGHT == 172);
    assert(!LCD_Clear(0) && transfers == 0);
    fail_on = 3;
    assert(!LCD_Init() && !LCD_DrawPixel(0, 0, 0));
    assert(LCD_Init() && enabled);
    assert(LCD_Clear(0xffffff) && written == LCD_WIDTH*LCD_HEIGHT);
    assert(windows == 1 && fills == 1 && blocks == 0);
    assert(pixels[0][0] == 0xffff && pixels[171][319] == 0xffff);
    assert(LCD_DrawPixel(319, 171, 0xff0000) && pixels[171][319] == 0xf800);
    assert(LCD_FillRect(255, 2, 3, 11, 0x00ff00));
    assert(pixels[2][255] == 0x07e0 && pixels[12][257] == 0x07e0);
    assert(pixels[13][257] == 0xffff);
    written = 0;
    assert(LCD_DrawLine(8, 4, 5, 1, 0x0000ff) && written == 4);
    for (unsigned row = 1; row <= 4; ++row) assert(pixels[row][row+4] == 31);
    assert(LCD_DrawLine(9, 171, 9, 0, 0) && written == 176);
    assert(LCD_DrawLine(319, 9, 0, 9, 0) && written == 496);
    assert(fills == 9 && blocks == 0);
    test_render();
    test_text();
    test_digits();
    unsigned before = transfers;
    assert(!LCD_FillRect(1, 1, UINT_MAX, 1, 0));
    assert(!LCD_FillRect(1, 1, 1, 0, 0));
    assert(!LCD_DrawString(309, 164, "AA", 0, 0));
    assert(!LCD_DrawString(0, 165, "A", 0, 0));
    assert(!LCD_DrawString(0, 0, NULL, 0, 0));
    assert(!LCD_DrawString(0, 0, "", 0, 0));
    assert(!LCD_DrawStringScaled(0, 0, "A", 0, 0, UINT_MAX));
    assert(!LCD_DrawStringScaled(0, 0, "A", 0, 0, 0));
    assert(!LCD_DrawStringScaled(0, 0, "ABC", 0, 0, 21));
    assert(!LCD_DrawLine(0, 0, 320, 171, 0));
    assert(!LCD_DrawPixel(319, 172, 0));
    assert(!LCD_Render(0, 0, 1, 1, NULL, NULL));
    assert(!LCD_Render(0, 0, 0, 1, pattern, NULL));
    assert(!LCD_Render(0, 1, 1, UINT_MAX, pattern, NULL));
    assert(transfers == before);
    for (unsigned step = 1; step <= 6; ++step) {
        fail_on = transfers + step;
        assert(!LCD_Clear(0) && transfers == fail_on);
    }
    fail_on = transfers + 7;
    written = 0;
    assert(!LCD_Render(0, 0, 320, 3, pattern, NULL) && transfers == fail_on);
    assert(written == 320 && LCD_Clear(0) && phase == COL);
    puts("PASS LCD landscape window, RGB565 repeat/stream, row packing, scaled text, SPI failures");
    return 0;
}
