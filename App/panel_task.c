#include "panel_task.h"
#include "panel.h"
#include "console.h"
#include "input_events.h"
#include "led.h"
#include "bsp.h"
#include "FreeRTOS.h"
#include "task.h"

static bool leds, logging;

void PanelTask_Init(bool use_led, bool use_console)
{
    leds = use_led;
    logging = use_console;
    if (leds) LED_Init();
}

static bool update_lights(PanelState old, PanelState state)
{
    if (!state.enabled) {
        if (!old.enabled) return true;
        LED_EffectStop();
        return LED_Off();
    }
    if (!old.enabled || old.effect != state.effect) LED_EffectStart(state.effect);
    LED_SetBrightness(state.brightness);
    return LED_EffectTick();
}

void panel_task(void *unused)
{
    (void)unused;
    PanelState state = { EFFECT_PRIDE, 100, true };
    if (leds) LED_EffectStart(state.effect);
    if (logging) {
        BSP_SleepMs(60);
        Console_Start();
    }
    TickType_t last = xTaskGetTickCount();
    unsigned frames = 0, led_errors = 0;
    for (;;) {
        InputEvent_t event;
        PanelState old = state;
        for (unsigned i = 0; i < INPUT_QUEUE_DEPTH && InputEvents_Take(&event); ++i) {
            Panel_Apply(&state, event);
            if (logging) Console_Input(event);
        }
        if (leds && !update_lights(old, state)) ++led_errors;
        if (logging) {
            Console_Flush();
            if (frames++ % 100 == 0)
                Console_Status(state.effect, state.enabled ? state.brightness : 0, led_errors);
        }
        vTaskDelayUntil(&last, pdMS_TO_TICKS(LED_EFFECT_PERIOD_MS));
    }
}
