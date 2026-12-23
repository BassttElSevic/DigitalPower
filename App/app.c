#include "app.h"
#include "bsp.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "panel.h"
#include "led.h"
#include "uart.h"
#include "i2c.h"
#include "telemetry.h"
#if WITH_LCD
#include "lcd.h"
#endif

enum { EVENT_COUNT = 32 };
static StaticQueue_t event_control;
static uint8_t event_storage[EVENT_COUNT * sizeof(InputEvent_t)];
static QueueHandle_t events;
static volatile uint32_t scans, lost_events;
static volatile uint32_t led_errors;
#if WITH_LCD
static volatile int lcd_result;
#endif

static void scan_task(void *unused)
{
    (void)unused;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        InputEvent_t e = Input_Scan();
        ++scans;
        if ((e.pressed || e.released || e.delta) && xQueueSend(events, &e, 0) != pdPASS)
            ++lost_events;
        vTaskDelayUntil(&last, pdMS_TO_TICKS(1));
    }
}

#if CV6
static void power_task(void *unused)
{
    (void)unused;
    Telemetry_Session();
    for (;;) vTaskSuspend(NULL); /* Never restart a completed session. */
}
#else
static void log_event(InputEvent_t e)
{
    UART_SendString("INPUT ");
    UART_SendUInt(e.pressed);
    UART_SendByte(' ');
    UART_SendUInt(e.released);
    UART_SendByte(' ');
    UART_SendUInt(e.held);
    UART_SendByte(' ');
    UART_SendInt(e.delta);
    UART_SendString("\r\n");
}
#endif

static void panel_task(void *unused)
{
    (void)unused;
    PanelState state = { EFFECT_PRIDE, 100, true };
    LED_EffectStart(state.effect);
    TickType_t last = xTaskGetTickCount();
#if !CV6
    BSP_SleepMs(60);
    UART_SendString("PANEL_RTOS\r\n");
    last = xTaskGetTickCount();
    unsigned frames = 0;
#endif
    for (;;) {
        InputEvent_t e;
        PanelState old = state;
        for (unsigned i = 0; i < EVENT_COUNT && xQueueReceive(events, &e, 0) == pdPASS; ++i) {
            Panel_Apply(&state, e);
#if !CV6
            log_event(e);
#endif
        }
        if (state.enabled) {
            if (!old.enabled || old.effect != state.effect) LED_EffectStart(state.effect);
            LED_SetBrightness(state.brightness);
            if (!LED_EffectTick()) ++led_errors;
        } else if (old.enabled) {
            LED_EffectStop();
            if (!LED_Off()) ++led_errors;
        }
#if !CV6
#if WITH_LCD
        if (lcd_result) {
            UART_SendString(lcd_result == 1 ? "LCD SPI OK\r\n" : "LCD SPI ERROR\r\n");
            lcd_result = 0;
        }
#endif
        if (frames++ % 100 == 0) {
            UART_SendString("PANEL ");
            UART_SendUInt(state.effect);
            UART_SendByte(' ');
            UART_SendUInt(state.enabled ? state.brightness : 0);
            UART_SendByte(' ');
            UART_SendUInt(lost_events);
            UART_SendByte(' ');
            UART_SendUInt(led_errors);
            UART_SendByte(' ');
            UART_SendUInt(scans);
            UART_SendString("\r\n");
        }
#endif
        vTaskDelayUntil(&last, pdMS_TO_TICKS(LED_EFFECT_PERIOD_MS));
    }
}

#if WITH_LCD
static void lcd_task(void *unused)
{
    (void)unused;
    bool ok = LCD_Init() && LCD_Clear(COLOR_BLACK) &&
              LCD_DrawString(8, 12, "DigitalPower", COLOR_WHITE, COLOR_BLACK) &&
              LCD_FillRect(8, 40, 52, 24, COLOR_PINK) &&
              LCD_FillRect(60, 40, 52, 24, COLOR_PURPLE) &&
              LCD_FillRect(112, 40, 52, 24, COLOR_BLUE);
    lcd_result = ok ? 1 : -1;
    for (;;) vTaskSuspend(NULL);
}
#endif

#define START_TASK(fn, words, priority) do {                              \
    static StaticTask_t tcb;                                              \
    static StackType_t stack[words];                                      \
    TaskHandle_t handle = xTaskCreateStatic(fn, #fn, words, NULL, priority, stack, &tcb); \
    configASSERT(handle);                                                 \
} while (0)

void App_Init(void)
{
    Input_Init();
    LED_Init();
    events = xQueueCreateStatic(EVENT_COUNT, sizeof(InputEvent_t), event_storage, &event_control);
    configASSERT(events);
    START_TASK(scan_task, 256, 4);
    /* Flash retains the control library. Only the CV6 SRAM target starts it. */
#if CV6
    I2C_Init();
    START_TASK(power_task, 768, 3);
#endif
    START_TASK(panel_task, 512, 2);
#if WITH_LCD
    START_TASK(lcd_task, 512, 1);
#endif
}
