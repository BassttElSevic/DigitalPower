#include "ina236.h"
#include "i2c.h"
#include <assert.h>
#include <stdio.h>

static int sample;
int I2C3_Read16(unsigned ch, unsigned reg)
{
    assert(ch == 0x40 || ch == 0x41 || ch == 0x43);
    if (reg == 0x3e) return 0x5449;
    if (reg == 0x3f) return 0xa080;
    if (reg == 0) return 0x4127;
    return sample;
}

int main(void)
{
    int32_t ua;
    assert(INA236_Init(INA_SWITCH) && !INA236_Init(0x42));
    sample = 3750;
    assert(INA236_VoltageMv(INA_OUTPUT) == 6000);
    sample = 0xffff;
    assert(INA236_CurrentUa(INA_SWITCH, &ua) && ua == -250);
    assert(INA236_CurrentUa(INA_INPUT, &ua) && ua == -1250);
    sample = 400;
    assert(INA236_CurrentUa(INA_OUTPUT, &ua) && ua == 100000);
    sample = -1;
    assert(!INA236_CurrentUa(INA_INPUT, &ua) && ua == 100000);
    assert(INA236_VoltageMv(INA_OUTPUT) == -1);
    puts("PASS: INA236 address, conversion, signed samples and bus failure");
}
