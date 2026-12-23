#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Optional TB147-01-08-B (ST7789P3), portrait. Call from one low-priority
 * task only. Writes are synchronous, preemptible and use no framebuffer.
 * Colors are 0xRRGGBB, including the macros from colors.h.
 * A successful write confirms SPI transmission only. U15 has no MISO. */
enum { LCD_WIDTH = 172, LCD_HEIGHT = 320 };
bool LCD_Init(void);
bool LCD_Clear(uint32_t color);
bool LCD_DrawPixel(unsigned x, unsigned y, uint32_t color);
/* Reject empty or out-of-range rectangles, lines and text. No clipping. */
bool LCD_FillRect(unsigned x, unsigned y, unsigned w, unsigned h, uint32_t color);
bool LCD_DrawLine(unsigned x0, unsigned y0, unsigned x1, unsigned y1, uint32_t color);
/* 6x8 cells. Latin letters display in uppercase. Unknown glyphs use '?'. */
bool LCD_DrawString(unsigned x, unsigned y, const char *text, uint32_t fg, uint32_t bg);
