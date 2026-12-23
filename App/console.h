#pragma once
#include "input.h"

void Console_Start(void);
void Console_Input(InputEvent_t e);
void Console_Status(unsigned effect, unsigned level, unsigned led_errors);
/* One pending diagnostic, string literal only. Panel task owns UART writes. */
void Console_Post(const char *message);
void Console_Flush(void);
