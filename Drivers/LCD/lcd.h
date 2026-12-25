#pragma once
#include <stdbool.h>
#include <stdint.h>

/* TB147-01-08-B (ST7789P3), landscape. Use -DLCD_MADCTL=0xa0 to flip.
 * One task owns the synchronous bus and shared scratch buffer.
 * Color arguments are 0xRRGGBB, including the macros from colors.h.
 * A successful write confirms SPI transmission only. U15 has no MISO. */
#ifndef LCD_MADCTL
#define LCD_MADCTL 0x70
#endif
enum { LCD_WIDTH = 320, LCD_HEIGHT = 172 };
static inline uint16_t LCD_RGB565(uint32_t rgb)
{
    return ((rgb >> 8) & 0xf800U) | ((rgb >> 5) & 0x07e0U) | ((rgb >> 3) & 0x001fU);
}
bool LCD_Init(void);
bool LCD_Clear(uint32_t color);
bool LCD_DrawPixel(unsigned x, unsigned y, uint32_t color);
/* Reject empty or out-of-range rectangles, lines and text. No clipping. */
bool LCD_FillRect(unsigned x, unsigned y, unsigned w, unsigned h, uint32_t color);
bool LCD_DrawLine(unsigned x0, unsigned y0, unsigned x1, unsigned y1, uint32_t color);
/* Render one window top to bottom. Fill count native RGB565 words starting
 * at absolute (x,y). Do not retain dst or call the driver from a callback. */
typedef void (*LCD_RowFn)(uint16_t *dst, unsigned x, unsigned y, unsigned count, void *ctx);
bool LCD_Render(unsigned x, unsigned y, unsigned w, unsigned h, LCD_RowFn render, void *ctx);
/* 6x8 cells. Latin letters display in uppercase. Unknown glyphs use '?'. */
bool LCD_DrawString(unsigned x, unsigned y, const char *text, uint32_t fg, uint32_t bg);
bool LCD_DrawStringScaled(unsigned x, unsigned y, const char *text, uint32_t fg, uint32_t bg,
                          unsigned scale);
/* Opaque numeric cell. Supply '0'..'9', '.', '-' or a space to erase. */
enum { LCD_DIGIT_WIDTH = 40, LCD_DIGIT_HEIGHT = 64 };
bool LCD_DrawDigit(unsigned x, unsigned y, char ch, uint32_t fg, uint32_t bg);
