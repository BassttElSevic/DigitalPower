#pragma once
#include <stdbool.h>

enum {
    MP_REF_L = 0, MP_REF_H = 1, MP_CTRL = 2, MP_CTRL2 = 3, MP_ILIM = 4, MP_STATUS = 5,
    MP_OFF = 0x44, MP_GO = 0x02, MP_ENABLE = 0x01, MP_FAULTS = 0x1e
};

int MP2984_Read(unsigned reg);
int MP2984_GetStatus(void);
void MP2984_InitInterruptPin(void);
bool MP2984_InterruptLow(void);
bool MP2984_Disable(void);
bool MP2984_EnableCV6(void);
const char *MP2984_ConfigureCV6(void);
bool MP2984_ReferenceOK(bool allow_previous_14v);
