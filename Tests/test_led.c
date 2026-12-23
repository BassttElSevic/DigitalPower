#include "led.h"
#include "led_effect.h"
#include "ws2812b.h"
#include <assert.h>
#include <stdio.h>

static uint32_t frame[LED_COUNT];
static unsigned sent;
static bool dma_error;

void WS2812_Init(void) { sent = 0; }

bool WS2812_Send(const uint32_t rgb[LED_COUNT])
{
    uint32_t pwm[WS_WORDS];
    WS2812_Encode(rgb, pwm);
    assert(WS_PERIOD == 62 && WS_WORDS == 75);
    unsigned k = 0;
    for (unsigned i = 0; i < LED_COUNT; ++i) {
        const unsigned shift[] = {8, 16, 0}; /* GRB */
        uint32_t actual = 0;
        for (unsigned c = 0; c < 3; ++c) {
            unsigned value = 0;
            for (unsigned bit = 0; bit < 8; ++bit) {
                unsigned high = pwm[k++];
                assert(high == 16 || high == 31);
                value = 2U * value + (high == 31);
            }
            actual |= value << shift[c];
        }
        assert(actual == rgb[i]);
        frame[i] = actual;
    }
    while (k < WS_WORDS) assert(pwm[k++] == 0);
    ++sent;
    return !dma_error;
}

int main(void)
{
    LED_Init();
    assert(LED_SetRGB(0, 17, 231, 54));
    assert(LED_SetColor(1, COLOR_PINK));
    assert(LED_SetColor(2, COLOR_BLUE));
    assert(!LED_SetColor(3, COLOR_GREEN));
    assert(!LED_SetColor(1, 0x1000000U));
    assert(!LED_SetRGB(~0U, 0, 0, 0));
    assert(sent == 0 && LED_Show());
    assert(frame[0] == 0x11e736 && frame[1] == 0xff69b4 && frame[2] == 0xff);

    LED_SetAll(COLOR_WHITE);
    assert(LED_SetBrightness(50) && !LED_SetBrightness(101) && LED_Show());
    for (unsigned i = 0; i < LED_COUNT; ++i) assert(frame[i] == 0x808080);
    assert(LED_SetBrightness(0) && LED_Show() && frame[1] == 0);
    assert(LED_SetBrightness(100) && LED_Show() && frame[1] == COLOR_WHITE);
    assert(LED_Off() && frame[0] == 0 && frame[1] == 0 && frame[2] == 0);
    dma_error = true;
    assert(!LED_Show());
    dma_error = false;

    const uint32_t original[] = {0x500016, 0x2a0727, 0x000438};
    assert(LED_EffectStart(EFFECT_PRIDE));
    assert(!LED_EffectStart((LED_Effect)99));
    for (unsigned f = 0; f <= 600; ++f) {
        assert(LED_EffectTick());
        if (f % 200 == 0)
            for (unsigned i = 0; i < LED_COUNT; ++i)
                assert(frame[i] == original[(i + f / 200) % 3]);
    }
    assert(LED_EffectStart(EFFECT_BREATH));
    for (unsigned f = 0; f <= 400; ++f) {
        assert(LED_EffectTick());
        assert(frame[0] == frame[1] && frame[1] == frame[2]);
        if (f == 0 || f == 400) assert(!frame[0]);
        if (f == 200) assert(frame[0] == original[0]);
    }
    assert(LED_EffectStart(EFFECT_RAINBOW));
    for (unsigned f = 0; f <= 600; ++f) {
        assert(LED_EffectTick());
        if (f == 0 || f == 600)
            assert(frame[0] == 0x400000 && frame[1] == 0x4000 && frame[2] == 0x40);
    }
    LED_EffectStop();
    unsigned stopped_at = sent;
    assert(LED_EffectTick() && sent == stopped_at);
    puts("PASS LED: RGB888, brightness, GRB timing words, DMA error, 3 effects");
    return 0;
}
