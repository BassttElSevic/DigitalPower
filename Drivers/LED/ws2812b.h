#pragma once
#include "led.h"

/* Internal transport. TIM2 at 48 MHz with three zeroes to drain CCR4 preload. */
enum {
    WS_PERIOD = 62, WS_ZERO = 16, WS_ONE = 31,
    WS_WORDS = LED_COUNT * 24 + 3
};

static inline void WS2812_Encode(const uint32_t rgb[LED_COUNT], uint32_t pwm[WS_WORDS])
{
    unsigned n = 0;
    for (unsigned i = 0; i < LED_COUNT; ++i) {
        uint32_t grb = ((rgb[i] & 0xff00U) << 8) |
                       ((rgb[i] & 0xff0000U) >> 8) | (rgb[i] & 0xffU);
        for (uint32_t bit = 1U << 23; bit; bit >>= 1)
            pwm[n++] = (grb & bit) ? WS_ONE : WS_ZERO;
    }
    while (n < WS_WORDS) pwm[n++] = 0;
}

void WS2812_Init(void);
bool WS2812_Send(const uint32_t rgb[LED_COUNT]);
