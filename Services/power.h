#pragma once
#include <stdbool.h>
#include <stdint.h>

/* One power task owns the buses. Other tasks read a copy via Power_GetData. */
typedef struct {
    uint32_t elapsed_ms;
    int vin_mv, vout_mv;
    int32_t iin_ua, iout_ua;
    int32_t pin_mw, pout_mw;
    unsigned status;
} PowerData_t;

bool Power_GetData(PowerData_t *out);
const char *Power_Precheck(void);
const char *Power_HoldCV6(void);
bool Power_EnsureOff(void);
