#include "power.h"
#include "ina236.h"
#include "mp2984.h"
#include "telemetry.h"
#include "bsp.h"
#include <stddef.h>

enum { REPORT_US = 100000U };

static const char *standby(void)
{
    int vin = INA236_VoltageMv(INA_INPUT), vout = INA236_VoltageMv(INA_OUTPUT);
    if (vin < 11000 || vin > 13000) return "VIN";
    if (vout < 0 || vout > 300) return "VOUT_PREBIAS";
    if (MP2984_Read(MP_CTRL) != MP_OFF) return "CONTROL1";
    int ctrl2 = MP2984_Read(MP_CTRL2);
    if (ctrl2 < 0 || (ctrl2 & 0x0f) != 5) return "PROTECTION";
    int status = MP2984_GetStatus();
    if (status < 0 || (status & MP_FAULTS)) return "STATUS";
    return NULL;
}

static const char *validate(bool before_config)
{
    if (!INA236_Init(INA_INPUT)) return "INA_INPUT";
    if (!INA236_Init(INA_OUTPUT)) return "INA_OUTPUT";
    if (!MP2984_ReferenceOK(before_config)) return "REFERENCE";
    if (MP2984_Read(MP_ILIM) < 0) return "ILIM_READ";
    return standby();
}

const char *Power_Precheck(void)
{
    return validate(true);
}

static const char *run(void)
{
    unsigned start = BSP_Micros(), last_tick = start, last_report = start, ms = 0;
    bool settled = false, reported = false;
    if (!MP2984_EnableCV6()) return "ENPWR";
    for (;;) {
        if (Telemetry_StopRequested()) return NULL;
        int status = MP2984_GetStatus();
        if (status < 0 || (status & MP_FAULTS)) return "MP_FAULT";
        int out = INA236_VoltageMv(INA_OUTPUT);
        if (out < 0 || out > 6400) return "VOUT_HIGH_OR_IO";
        int in = INA236_VoltageMv(INA_INPUT);
        if (in < 11000 || in > 13000) return "VIN";
        int16_t si, so;
        if (!INA236_ReadShunt(INA_INPUT, &si) || !INA236_ReadShunt(INA_OUTPUT, &so))
            return "SHUNT_IO";
        /* Only take short unsigned differences. TIM5 wraps every ~71.6 min. */
        unsigned now = BSP_Micros();
        unsigned delta_ms = (now - last_tick) / 1000U;
        last_tick += delta_ms * 1000U;
        ms += delta_ms;
        if (now - start >= 25000U) settled = true;
        if (settled) {
            if ((status & 1) || out < 5600) return "NOT_REGULATED";
            if (si > 144 || si < -80 || so > 400 || so < -400) return "NOT_IDLE";
        }
        if ((!reported && now - start >= 30000U) ||
            (reported && now - last_report >= REPORT_US)) {
            if (MP2984_Read(MP_CTRL) != (MP_OFF | MP_ENABLE)) return "CTRL_CHANGED";
            if (!MP2984_ReferenceOK(false)) return "REF_CHANGED";
            int ctrl2 = MP2984_Read(MP_CTRL2), limit = MP2984_Read(MP_ILIM);
            if (ctrl2 < 0 || (ctrl2 & 0x0f) != 5 || limit < 0 || (limit & 7))
                return "PROTECTION_CHANGED";
            Telemetry_Sample(ms, in, out, si, so, status);
            last_report = now;
            reported = true;
        }
        BSP_SleepMs(1);
    }
}

static const char *shutdown_cv(const char *reason)
{
    /* Even a failed enable transaction may already have taken effect. */
    int ctrl = -1;
    for (unsigned i = 0; i < 3 && ctrl != MP_OFF; ++i) {
        MP2984_Disable();
        ctrl = MP2984_Read(MP_CTRL);
    }
    if (ctrl != MP_OFF) return "UNCONFIRMED";
    BSP_SleepMs(251);
    int mv = INA236_VoltageMv(INA_OUTPUT);
    int status = MP2984_GetStatus();
    Telemetry_Off(ctrl, mv, status);
    if (mv < 0 || mv > 300) return "UNCONFIRMED";
    if (!reason && (status < 0 || (status & MP_FAULTS))) return "FINAL_STATUS";
    return reason;
}

bool Power_EnsureOff(void)
{
    /* A latched converter fault must not cause endless writes once off is verified. */
    static const char retry[] = "RETRY";
    return shutdown_cv(retry) == retry;
}

const char *Power_HoldCV6(void)
{
    const char *reason = Power_Precheck();
    if (reason) return reason;
    reason = MP2984_ConfigureCV6();
    if (!reason) reason = validate(false);
    if (!reason && !Telemetry_StopRequested()) reason = run();
    return shutdown_cv(reason);
}
