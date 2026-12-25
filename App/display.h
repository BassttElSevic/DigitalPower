#pragma once
/* The panel task publishes the latest detent and owns the console. */
void Display_Select(unsigned detent);
void Display_Report(void);
void lcd_task(void *unused);
