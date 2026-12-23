#include "ina236.h"
#include "i2c.h"

static bool valid(INA236_Channel ch)
{
    return ch == INA_INPUT || ch == INA_OUTPUT || ch == INA_SWITCH;
}

bool INA236_Init(INA236_Channel ch)
{
    return valid(ch) && I2C3_Read16(ch, 0x3e) == 0x5449 &&
           I2C3_Read16(ch, 0x3f) == 0xa080 && I2C3_Read16(ch, 0) == 0x4127;
}

int INA236_VoltageMv(INA236_Channel ch)
{
    if (!valid(ch)) return -1;
    int raw = I2C3_Read16(ch, 2);
    if (raw < 0 || raw > 32767) return -1;
    return (raw * 8 + 2) / 5;
}

bool INA236_ReadShunt(INA236_Channel ch, int16_t *raw)
{
    if (!raw || !valid(ch)) return false;
    int code = I2C3_Read16(ch, 1);
    if (code < 0 || (unsigned)code > UINT16_MAX) return false;
    *raw = (int16_t)code;
    return true;
}

int32_t INA236_ToMicroamps(INA236_Channel ch, int16_t raw)
{
    /* Default range: 2.5 uV/LSB. Conversion assumes a validated channel. */
    return raw * (ch == INA_INPUT ? 1250 : 250);
}

bool INA236_CurrentUa(INA236_Channel ch, int32_t *ua)
{
    int16_t raw;
    if (!ua || !INA236_ReadShunt(ch, &raw)) return false;
    *ua = INA236_ToMicroamps(ch, raw);
    return true;
}

