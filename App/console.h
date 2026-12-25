#pragma once
#include "input.h"

void Console_Start(void);
void Console_Input(InputEvent_t e);
void Console_Status(unsigned effect, unsigned level, unsigned led_errors);
void Console_Art(unsigned phase, uint32_t frames, uint32_t full_us, uint32_t lake_us);
/* One pending diagnostic, string literal only. Panel task owns UART writes. */
void Console_Post(const char *message);
void Console_Flush(void);
