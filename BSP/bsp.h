#pragma once
#include <stdint.h>
#include <stdbool.h>

#define BSP_SYS_HZ 48000000U
#define BSP_APB1_HZ (BSP_SYS_HZ / 2U)
#define BSP_APB2_HZ BSP_SYS_HZ

void BSP_Init(void);
uint32_t BSP_Micros(void);
void BSP_DelayUs(uint32_t us);
void BSP_SleepMs(unsigned ms);
