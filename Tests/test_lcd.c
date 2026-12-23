/* Host-only. Simulate the panel's address window and RAMWR auto-increment. */
#include "lcd.h"
#include "lcd_spi.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>

static uint16_t pixels[LCD_HEIGHT][LCD_WIDTH];
static unsigned command, x0, x1, y0, y1, x, y, written, transfers, fail_on;
static bool slept, enabled;

void LCD_BusInit(void) { slept = enabled = false; }
void LCD_WaitMs(unsigned ms) { assert(command == 0x11 && ms >= 120); slept = true; }

bool LCD_BusWrite(bool data, const uint8_t *bytes, size_t length)
{
    assert(length && bytes);
    if (++transfers == fail_on) return false;
    if (!data) {
        assert(length == 1);
        command = *bytes;
        if (command == 0x29) { assert(slept); enabled = true; }
        if (command == 0x2c) { assert(enabled); x = x0; y = y0; }
    } else if (command == 0x2a || command == 0x2b) {
        assert(length == 4);
        unsigned a = bytes[0] * 256 + bytes[1], b = bytes[2] * 256 + bytes[3];
        assert(a <= b);
        if (command == 0x2a) {
            assert(a >= 34 && b < 34+LCD_WIDTH);
            x0 = a-34; x1 = b-34;
        } else {
            assert(b < LCD_HEIGHT);
            y0 = a; y1 = b;
        }
    } else if (command == 0x2c) {
        assert(!(length & 1));
        for (size_t i = 0; i < length; i += 2) {
            assert(y <= y1);
            pixels[y][x] = bytes[i] * 256 + bytes[i+1];
            if (++x > x1) { x = x0; ++y; }
            ++written;
        }
    }
    return true;
}

int main(void)
{
    assert(!LCD_Clear(0) && transfers == 0);
    fail_on = 3;
    assert(!LCD_Init() && !LCD_DrawPixel(0, 0, 0));
    assert(LCD_Init() && enabled);
    assert(LCD_Clear(0xffffff) && written == LCD_WIDTH*LCD_HEIGHT);
    assert(pixels[0][0] == 0xffff && pixels[319][171] == 0xffff);
    assert(LCD_DrawPixel(171, 319, 0xff0000) && pixels[319][171] == 0xf800);
    assert(LCD_FillRect(2, 255, 11, 3, 0x00ff00));
    assert(pixels[255][2] == 0x07e0 && pixels[257][12] == 0x07e0);
    assert(pixels[257][13] == 0xffff);
    written = 0;
    assert(LCD_DrawLine(8, 4, 5, 1, 0x0000ff) && written == 4);
    for (unsigned row = 1; row <= 4; ++row) assert(pixels[row][row+4] == 31);
    assert(LCD_DrawLine(9, 319, 9, 0, 0) && written == 324);
    assert(LCD_DrawLine(171, 9, 0, 9, 0) && written == 496);
    assert(LCD_DrawString(160, 312, "a1", 0xff0000, 0x0000ff));
    assert(pixels[312][160] == 31 && pixels[312][161] == 0xf800);
    assert(pixels[319][171] == 31);
    unsigned before = transfers;
    assert(!LCD_FillRect(1, 1, UINT_MAX, 1, 0));
    assert(!LCD_FillRect(1, 1, 1, 0, 0));
    assert(!LCD_DrawString(161, 312, "AA", 0, 0));
    assert(!LCD_DrawString(0, 313, "A", 0, 0));
    assert(!LCD_DrawLine(0, 0, 172, 319, 0));
    assert(!LCD_DrawPixel(171, 320, 0));
    assert(transfers == before);
    fail_on = transfers + 7;
    assert(!LCD_Clear(0) && transfers == fail_on);
    puts("PASS LCD command sequence, window, RGB565, text, bounds, SPI failures");
    return 0;
}
