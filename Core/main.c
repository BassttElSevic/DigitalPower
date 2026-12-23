#include "app.h"
#include "board_tests.h"
#include "bsp.h"
#include "console.h"
#include "display.h"
#include "input_events.h"
#include "led.h"
#include "panel_task.h"
#include "FreeRTOS.h"
#include "task.h"

int main(void)
{
    BSP_Init();
    App_Init();
    vTaskStartScheduler();
    System_Halt();
}

/* App_Init selects the tasks. The tests run only after the scheduler starts. */
static bool leds, logging;

void PanelTask_Init(bool use_led, bool use_console)
{
    leds = use_led;
    logging = use_console;
    if (leds) LED_Init();
}

void panel_task(void *unused)
{
    (void)unused;
    PanelState state = PANEL_INITIAL_STATE;
    PanelState shown = {0};
    if (logging) {
        BSP_SleepMs(60);
        Console_Start();
    }
    TickType_t last = xTaskGetTickCount();
    unsigned frames = 0, led_errors = 0;
    for (;;) {
        InputEvent_t event;
        for (unsigned i = 0; i < INPUT_QUEUE_DEPTH && InputEvents_Take(&event); ++i) {
            Panel_Apply(&state, event);
            if (logging) Console_Input(event);
        }
        if (leds && !Panel_Show(&shown, state)) ++led_errors;
        if (logging) {
            Console_Flush();
            if (frames++ % 100 == 0)
                Console_Status(state.manual ? PANEL_MANUAL : state.effect,
                               state.enabled ? 100 : 0, led_errors);
        }
        vTaskDelayUntil(&last, pdMS_TO_TICKS(LED_EFFECT_PERIOD_MS));
    }
}

void lcd_task(void *unused)
{
    (void)unused;
    bool ok = BoardTest_LCD();
    Console_Post(ok ? "LCD SPI OK\r\n" : "LCD SPI ERROR\r\n");
    for (;;) vTaskSuspend(NULL);
}
