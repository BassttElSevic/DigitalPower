#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void LCD_BusInit(void);
void LCD_WaitMs(unsigned ms);
bool LCD_BusWrite(bool data, const uint8_t *bytes, size_t length);
/* Synchronous, single LCD task. Pass 1..65535 native RGB565 pixels in
 * DMA-accessible memory, or one color to send count times when repeat is true.
 * WITH_LCD reserves this task's FreeRTOS notification for SPI2 TX. */
bool LCD_BusPixels(const uint16_t *pixels, size_t count, bool repeat);
