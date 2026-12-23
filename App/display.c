#include "display.h"
#include "lcd.h"
#include "colors.h"
#include "console.h"
#include "FreeRTOS.h"
#include "task.h"

/* Temporary test pattern until the display is fitted. */
void lcd_task(void *unused)
{
    (void)unused;
    bool ok = LCD_Init() && LCD_Clear(COLOR_BLACK) &&
              LCD_DrawString(8, 12, "DigitalPower", COLOR_WHITE, COLOR_BLACK) &&
              LCD_FillRect(8, 40, 52, 24, COLOR_PINK) &&
              LCD_FillRect(60, 40, 52, 24, COLOR_PURPLE) &&
              LCD_FillRect(112, 40, 52, 24, COLOR_BLUE);
    Console_Post(ok ? "LCD SPI OK\r\n" : "LCD SPI ERROR\r\n");
    for (;;) vTaskSuspend(NULL);
}
