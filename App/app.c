#include "app.h"
#include "FreeRTOS.h"
#include "task.h"
#include "input_events.h"
#include "panel_task.h"
#include "display.h"
#include "can.h"
#include "uart.h"
#include "i2c.h"
#include "mp2984.h"
#include "telemetry.h"

static void power_task(void *unused)
{
    (void)unused;
    Telemetry_Session();
    for (;;) vTaskSuspend(NULL); /* Never restart a completed session. */
}

#define START_TASK(fn, words, priority) do {                              \
    static StaticTask_t tcb;                                              \
    static StackType_t stack[words];                                      \
    TaskHandle_t handle = xTaskCreateStatic(fn, #fn, words, NULL, priority, stack, &tcb); \
    configASSERT(handle);                                                 \
} while (0)

void App_Init(void)
{
    /* Only the two dedicated SRAM tests override the Flash defaults. */
    const bool start_console = true;
    const bool start_inputs  = true;
    const bool start_leds    = true;
    const bool start_can     = false;
    const bool start_lcd     = WITH_LCD;  /* false until the screen is fitted */
    const bool start_power   = CV6;       /* false in panel-flash */

    if (start_console || start_power) UART_Init();
    if (start_inputs) {
        InputEvents_Init();
        START_TASK(scan_task, 256, 4);
    }

    /* The CV6 protocol requires exclusive use of the serial port. */
    PanelTask_Init(start_leds, start_console && !start_power);
    START_TASK(panel_task, 512, 2);

    if (start_can) {
        CAN_Result result = CAN_Init(500000U, CAN_LISTEN_ONLY);
        configASSERT(result == CAN_OK);
    }
    if (start_lcd) {
        START_TASK(lcd_task, 512, 1);
    }
    if (start_power) {
        I2C_Init();
        MP2984_InitInterruptPin();
        START_TASK(power_task, 768, 3);
    }
}
