#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void LCD_BusInit(void);
void LCD_WaitMs(unsigned ms);
bool LCD_BusWrite(bool data, const uint8_t *bytes, size_t length);
