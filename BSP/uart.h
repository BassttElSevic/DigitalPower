#pragma once
#include <stdbool.h>
#include <stdint.h>

void UART_Init(void);
bool UART_SendByte(uint8_t byte);
bool UART_SendString(const char *text);
bool UART_SendInt(int32_t value);
bool UART_SendUInt(uint32_t value);
bool UART_Pending(void);
bool UART_ReadByte(uint8_t *byte, unsigned timeout_ms);
void UART_FlushRx(void);
