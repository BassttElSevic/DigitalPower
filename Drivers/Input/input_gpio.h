#pragma once
#include <stdint.h>

/* Read both encoder channels in the same IDR access. */
typedef struct { uint32_t a, c; } InputPins;
void Input_GPIOInit(void);
InputPins Input_ReadPins(void);
