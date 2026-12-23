#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    INA_INPUT = 0x40,   /* U3, R10 2 mOhm */
    INA_OUTPUT = 0x41,  /* U18, U6 10 mOhm */
    INA_SWITCH = 0x43   /* U19, U4 10 mOhm, IN- tied to ground */
} INA236_Channel;

bool INA236_Init(INA236_Channel channel); /* check identity and default range */
int INA236_VoltageMv(INA236_Channel channel); /* -1 on failure */
bool INA236_ReadShunt(INA236_Channel channel, int16_t *raw);
int32_t INA236_ToMicroamps(INA236_Channel channel, int16_t raw);
bool INA236_CurrentUa(INA236_Channel channel, int32_t *ua);
