#include "lcd.h"
#include "digits_40x64.inc"

typedef struct {
    unsigned top;
    char ch;
    uint16_t ink, paper;
} Digit;

static void digit_row(uint16_t *dst, unsigned x, unsigned y, unsigned count, void *ctx)
{
    (void)x;
    const Digit *cell = ctx;
    unsigned row = y - cell->top;
    const uint8_t *bits = 0;
    if (cell->ch >= '0' && cell->ch <= '9')
        bits = digits[cell->ch - '0'] + row * (LCD_DIGIT_WIDTH / 8);
    for (unsigned col = 0; col < count; ++col) {
        bool ink = bits && (bits[col / 8] & (1U << (col % 8)));
        if (cell->ch == '.') ink = row >= 50 && row < 58 && col >= 16 && col < 24;
        if (cell->ch == '-') ink = row >= 29 && row < 35 && col >= 7 && col < 33;
        dst[col] = ink ? cell->ink : cell->paper;
    }
}

bool LCD_DrawDigit(unsigned x, unsigned y, char ch, uint32_t fg, uint32_t bg)
{
    if ((ch < '0' || ch > '9') && ch != ' ' && ch != '-' && ch != '.') return false;
    Digit cell = {y, ch, LCD_RGB565(fg), LCD_RGB565(bg)};
    return LCD_Render(x, y, LCD_DIGIT_WIDTH, LCD_DIGIT_HEIGHT, digit_row, &cell);
}
