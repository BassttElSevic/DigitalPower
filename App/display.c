#include "display.h"
#include "board_tests.h"
#include "console.h"
#include "FreeRTOS.h"
#include "task.h"

/* Temporary test pattern until the display is fitted. */
void lcd_task(void *unused)
{
    (void)unused;
    bool ok = BoardTest_LCD();
    Console_Post(ok ? "LCD SPI OK\r\n" : "LCD SPI ERROR\r\n");
    for (;;) vTaskSuspend(NULL);
}
