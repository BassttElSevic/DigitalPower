#pragma once
#include "input.h"
#include <stdbool.h>

enum { INPUT_QUEUE_DEPTH = 32 };
void InputEvents_Init(void);
void scan_task(void *unused);
bool InputEvents_Take(InputEvent_t *event);
uint32_t InputEvents_Scans(void);
uint32_t InputEvents_Dropped(void);
