#include "console.h"
#include "uart.h"
#include "input_events.h"
#include "FreeRTOS.h"
#include "task.h"

static const char *pending;

void Console_Post(const char *message)
{
    taskENTER_CRITICAL();
    pending = message;
    taskEXIT_CRITICAL();
}

void Console_Flush(void)
{
    taskENTER_CRITICAL();
    const char *message = pending;
    pending = NULL;
    taskEXIT_CRITICAL();
    if (message) UART_SendString(message);
}

void Console_Start(void) { UART_SendString("PANEL_RTOS\r\n"); }

void Console_Art(unsigned phase, uint32_t frames, uint32_t full_us, uint32_t flow_us, uint32_t pixels)
{
    UART_SendString("ART ");
    UART_SendUInt(phase);
    UART_SendByte(' ');
    UART_SendUInt(frames);
    UART_SendString("\r\nLCD_US ");
    UART_SendUInt(full_us);
    UART_SendByte(' ');
    UART_SendUInt(flow_us);
    UART_SendString("\r\nLCD_PX ");
    UART_SendUInt(pixels);
    UART_SendString("\r\n");
}

void Console_Input(InputEvent_t e)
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

void Console_Status(unsigned effect, unsigned level, unsigned led_errors)
{
    UART_SendString("PANEL ");
    UART_SendUInt(effect);
    UART_SendByte(' ');
    UART_SendUInt(level);
    UART_SendByte(' ');
    UART_SendUInt(InputEvents_Dropped());
    UART_SendByte(' ');
    UART_SendUInt(led_errors);
    UART_SendByte(' ');
    UART_SendUInt(InputEvents_Scans());
    UART_SendString("\r\n");
}
