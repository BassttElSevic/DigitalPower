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
static uint32_t frames, full_us, lake_us;

void Display_Select(unsigned detent) { requested = detent; }

void Display_Report(void)
{
    taskENTER_CRITICAL();
    unsigned phase = displayed;
    uint32_t count = frames;
    uint32_t full = full_us, lake = lake_us;
    taskEXIT_CRITICAL();
    if (count) Console_Art(phase, count, full, lake);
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
            else lake_us = elapsed;
            displayed = phase;
            ++frames;
            taskEXIT_CRITICAL();
            if (frames == 1) Console_Post("ART READY\r\n");
            /* Repaint immediately on a new detent, cap idle waves at 12.5 Hz. */
            while (phase == requested && xTaskGetTickCount() - start < pdMS_TO_TICKS(80))
                vTaskDelay(pdMS_TO_TICKS(5));
        }
    }
    Console_Post("LCD SPI ERROR\r\n");
    for (;;) vTaskSuspend(NULL);
}
