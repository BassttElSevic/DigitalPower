#pragma once
#include <stdbool.h>

void PanelTask_Init(bool use_led, bool use_console);
void panel_task(void *unused);
