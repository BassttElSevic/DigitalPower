#pragma once
#include "power.h"

bool Telemetry_StopRequested(void);
void Telemetry_Sample(unsigned ms, unsigned vin, unsigned vout, int si, int so, unsigned status);
void Telemetry_Off(int ctrl, int vout, int status);
void Telemetry_Session(void);
