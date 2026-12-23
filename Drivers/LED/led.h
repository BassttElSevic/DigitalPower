#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "colors.h"
#define LED_RGB(r, g, b) COLOR_RGB(r, g, b)

enum { LED_COUNT = 3 }; /* 0..2 map to LED3..LED5 respectively. */

/* Use from the LED task only. Setters stage a frame until LED_Show(). */
void LED_Init(void);
bool LED_SetRGB(unsigned index, uint8_t r, uint8_t g, uint8_t b);
bool LED_SetColor(unsigned index, uint32_t rgb);
void LED_SetAll(uint32_t rgb);
bool LED_SetBrightness(unsigned percent); /* 0..100, default 100 */
bool LED_Show(void); /* true on DMA completion */
bool LED_Off(void);  /* clear and send now; stop any effect separately */
