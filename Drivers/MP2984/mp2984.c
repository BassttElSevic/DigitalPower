#include "mp2984.h"
#include "bsp.h"
#include "i2c.h"
#include <stddef.h>

enum { REF_MV = 6000 / (1 + 110 / 10) }; /* R22/R23 */
_Static_assert(REF_MV == 500, "Unexpected feedback ratio");

int MP2984_Read(unsigned reg) { return I2C1_Read8(0x66, reg); }
int MP2984_GetStatus(void) { return MP2984_Read(MP_STATUS); }

static bool write_reg(unsigned reg, unsigned value)
{
    /* Only allow the four settings used in this single-voltage test. */
    if (!((reg == 0 && value == 4) || (reg == 1 && value == 0x3e) ||
          (reg == 2 && (value == 0x44 || value == 0x45 || value == 0x46)) ||
          /* D7:3 are preserved. U1 on this PCB reads 0x3F at power up. */
          (reg == 4 && (value == 8 || value == 0x38)))) return false;
    return I2C1_Write8(0x66, reg, value);
}

bool MP2984_ReferenceOK(bool allow_previous_14v)
{
    int lo = MP2984_Read(MP_REF_L), hi = MP2984_Read(MP_REF_H);
    return (lo == (REF_MV & 7) && hi == (REF_MV >> 3)) ||
           (allow_previous_14v && lo == 7 && hi == 145);
}

bool MP2984_Disable(void)
{
    return write_reg(MP_CTRL, MP_OFF);
}

bool MP2984_EnableCV6(void)
{
    if (MP2984_Read(MP_CTRL) != MP_OFF || !MP2984_ReferenceOK(false)) return false;
    int limit = MP2984_Read(MP_ILIM);
    if (limit != 0x38 && limit != 8) return false;
    return write_reg(MP_CTRL, MP_OFF | MP_ENABLE) &&
           MP2984_Read(MP_CTRL) == (MP_OFF | MP_ENABLE);
}

const char *MP2984_ConfigureCV6(void)
{
    if (MP2984_Read(MP_CTRL) != MP_OFF) return "CONTROL1";
    /* Keep D2 of CONTROL_1 high and the existing OCP/OVP and FSW settings.
       The lowest MP_ILIM code still corresponds to 2.6 A with U6 = 10 mOhm. */
    int limit = MP2984_Read(MP_ILIM);
    if (limit < 0 || !write_reg(MP_ILIM, limit & ~7U) || MP2984_Read(MP_ILIM) != (limit & ~7))
        return "ILIM";
    if (!write_reg(MP_REF_L, REF_MV & 7) || !write_reg(MP_REF_H, REF_MV >> 3) ||
        MP2984_Read(MP_REF_L) != (REF_MV & 7) || MP2984_Read(MP_REF_H) != (REF_MV >> 3))
        return "REF_WRITE";
    if (!write_reg(MP_CTRL, MP_OFF | MP_GO)) return "GO_WRITE";
    unsigned start = BSP_Micros();
    for (;;) {
        int c = MP2984_Read(MP_CTRL);
        if (c == MP_OFF) break;
        if (c != (MP_OFF | MP_GO) || BSP_Micros() - start > 100000U) return "GO_TIMEOUT";
        BSP_DelayUs(500);
    }
    if (MP2984_Read(MP_ILIM) != (limit & ~7)) return "ILIM_CHANGED";
    return NULL;
}

