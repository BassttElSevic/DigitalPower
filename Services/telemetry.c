#include "telemetry.h"
#include "ina236.h"
#include "mp2984.h"
#include "uart.h"
#include "bsp.h"
#include "FreeRTOS.h"
#include "task.h"

static PowerData_t latest;
static bool has_data, tx_error;

bool Power_GetData(PowerData_t *out)
{
    if (!out) return false;
    taskENTER_CRITICAL();
    bool ready = has_data;
    if (ready) *out = latest;
    taskEXIT_CRITICAL();
    return ready;
}

static bool field(int n)
{
    return UART_SendByte(' ') && UART_SendInt(n);
}

bool Telemetry_StopRequested(void) { return tx_error || UART_Pending(); }

void Telemetry_Sample(unsigned ms, unsigned vin, unsigned vout, int si, int so, unsigned status)
{
    PowerData_t data = {
        .elapsed_ms = ms, .vin_mv = vin, .vout_mv = vout, .status = status,
        .iin_ua = INA236_ToMicroamps(INA_INPUT, si),
        .iout_ua = INA236_ToMicroamps(INA_OUTPUT, so)
    };
    data.pin_mw = (int64_t)data.vin_mv * data.iin_ua / 1000000;
    data.pout_mw = (int64_t)data.vout_mv * data.iout_ua / 1000000;
    taskENTER_CRITICAL();
    latest = data;
    has_data = true;
    taskEXIT_CRITICAL();

    /* Keep wire units identical to the original CV6 monitor. */
    tx_error = !(UART_SendString("CV6 ") && UART_SendUInt(ms) &&
                 field(vin) && field(vout) && field(si) && field(so) &&
                 field(status) && UART_SendString("\r\n"));
}

void Telemetry_Off(int ctrl, int vout, int status)
{
    taskENTER_CRITICAL();
    has_data = false;
    taskEXIT_CRITICAL();
    UART_SendString("OFF");
    field(ctrl);
    field(vout);
    field(status);
    UART_SendString("\r\n");
}

static bool requested(void)
{
    uint32_t start = BSP_Micros();
    for (const char *p = "CV6ON!\n"; *p; ++p) {
        uint32_t elapsed = BSP_Micros() - start;
        uint8_t byte;
        if (elapsed >= 10000000U ||
            !UART_ReadByte(&byte, (10000000U - elapsed) / 1000U) ||
            byte != (uint8_t)*p) return false;
    }
    return !UART_Pending();
}

void Telemetry_Session(void)
{
    BSP_SleepMs(61);
    UART_FlushRx();
    if (!UART_SendString("CV6_HOLD\r\nPRE") ||
        !field(INA236_VoltageMv(INA_INPUT)) || !field(INA236_VoltageMv(INA_OUTPUT))) return;
    for (unsigned reg = 0; reg <= 6; ++reg)
        if (!field(MP2984_Read(reg))) return;
    if (!UART_SendString("\r\n")) return;
    const char *err = Power_Precheck();
    if (err) {
        UART_SendString("REJECT ");
        UART_SendString(err);
        UART_SendString("\r\n");
        return;
    }
    if (UART_Pending() || !UART_SendString("READY\r\n") || !requested()) return;
    err = Power_HoldCV6();
    if (err) {
        UART_SendString("FAULT ");
        UART_SendString(err);
        UART_SendString("\r\n");
        while (!Power_EnsureOff()) BSP_SleepMs(250);
    }
    UART_SendString("STOPPED\r\n");
}
