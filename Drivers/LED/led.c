#include "led.h"
#include "ws2812b.h"

static uint32_t colors[LED_COUNT];
static unsigned brightness;

void LED_Init(void)
{
    brightness = 100;
    LED_SetAll(COLOR_BLACK);
    WS2812_Init();
}

bool LED_SetColor(unsigned index, uint32_t rgb)
{
    if (index >= LED_COUNT || rgb > 0xffffffU) return false;
    colors[index] = rgb;
    return true;
}

bool LED_SetRGB(unsigned index, uint8_t r, uint8_t g, uint8_t b)
{
    return LED_SetColor(index, LED_RGB(r, g, b));
}

void LED_SetAll(uint32_t rgb)
{
    for (unsigned i = 0; i < LED_COUNT; ++i) LED_SetColor(i, rgb);
}

bool LED_SetBrightness(unsigned percent)
{
    if (percent > 100) return false;
    brightness = percent;
    return true;
}

bool LED_Show(void)
{
    uint32_t frame[LED_COUNT];
    for (unsigned i = 0; i < LED_COUNT; ++i) {
        frame[i] = 0;
        for (unsigned shift = 0; shift < 24; shift += 8) {
            unsigned value = (colors[i] >> shift) & 255U;
            frame[i] |= ((value * brightness + 50U) / 100U) << shift;
        }
    }
    return WS2812_Send(frame);
}

bool LED_Off(void)
{
    LED_SetAll(COLOR_BLACK);
    return LED_Show();
}
