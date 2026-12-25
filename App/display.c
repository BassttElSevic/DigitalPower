#include "display.h"
#include "board_tests.h"
#include "console.h"
#include "bsp.h"
#include "FreeRTOS.h"
#include "task.h"

/* Only the panel task consumes the input queue. A slow frame can skip
 * intermediate positions without dropping or reversing encoder steps. */
static volatile unsigned requested;
static unsigned displayed;
static uint32_t frames, full_us, flow_us, pixels;

void Display_Select(unsigned detent) { requested = detent; }

void Display_Report(void)
{
    taskENTER_CRITICAL();
    unsigned phase = displayed;
    uint32_t count = frames;
    uint32_t full = full_us, flow = flow_us, written = pixels;
    taskEXIT_CRITICAL();
    if (count) Console_Art(phase, count, full, flow, written);
}

void lcd_task(void *unused)
{
    (void)unused;
    if (BoardTest_LCD()) {
        Console_Post("LCD SPI OK\r\n");
        vTaskDelay(pdMS_TO_TICKS(450));
        for (;;) {
            TickType_t start = xTaskGetTickCount();
            unsigned phase = requested;
            uint32_t then = BSP_Micros();
            ArtUpdate update = BoardTest_Art(phase, frames);
            if (update == ART_ERROR) break;
            uint32_t elapsed = BSP_Micros() - then;
            taskENTER_CRITICAL();
            if (update == ART_SCENE) full_us = elapsed;
            else flow_us = elapsed;
            pixels = BoardTest_Pixels();
            displayed = phase;
            ++frames;
            taskEXIT_CRITICAL();
            if (frames == 1) Console_Post("ART READY\r\n");
            /* No extra pause if the next detent arrived during a transfer. */
            while (phase == requested && xTaskGetTickCount() - start < pdMS_TO_TICKS(50))
                vTaskDelay(pdMS_TO_TICKS(2));
        }
    }
    Console_Post("LCD SPI ERROR\r\n");
    for (;;) vTaskSuspend(NULL);
}
