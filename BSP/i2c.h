#pragma once
#include <stdbool.h>

/* Both buses have one owner (power task). Reads return -1 on bus error. */
void I2C_Init(void);
int I2C1_Read8(unsigned address, unsigned reg);
bool I2C1_Write8(unsigned address, unsigned reg, unsigned value);
int I2C3_Read16(unsigned address, unsigned reg);
