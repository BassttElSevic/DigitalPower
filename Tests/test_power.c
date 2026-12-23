/* Host-only test. Link with power.c + device drivers, never with the hardware drivers. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "power.h"
#include "bsp.h"
#include "i2c.h"
#include "ina236.h"
#include "telemetry.h"

enum scenario {
    NORMAL, LOW_INPUT, HIGH_INPUT, PREBIAS, WRONG_SENSOR, BAD_CONFIG,
    BAD_PROTECTION, LATCHED_FAULT, REF_MISMATCH, ILIM_MISMATCH, STUCK_GO,
    LOST_EN_ACK, OVERVOLT, UNDERVOLT, OCP, SENSOR_LOST, CANCEL,
    INPUT_CURRENT, OUTPUT_CURRENT, REVERSE_CURRENT, BAD_PG, INPUT_DROOP,
    OFF_BUS_LOST, OUTPUT_STILL_HIGH, PREVIOUS_14V, REVERT_AFTER_GO,
    TIMER_WRAP, WRAP_UNDERVOLT, CTRL_DRIFT, REF_DRIFT, ILIM_DRIFT, RETRY_OFF
};

#define TIMER_PERIOD (UINT64_C(1) << 32)

static struct {
    enum scenario test;
    uint64_t us, on_at, off_at, stop_after;
    unsigned reg[7], writes, enables, stops, reports, last_ms;
    bool go, link_down, stop_requested, off_seen;
} hw;

static bool live(void) { return (hw.reg[2] & 1) != 0; }
static bool injecting(void) { return live() && hw.us - hw.on_at >= 100000; }

unsigned BSP_Micros(void)
{
    /* Detect any forgotten timeout even if the code polls without a delay. */
    assert(hw.us < hw.stop_after + 2000000);
    return (uint32_t)hw.us++;
}

void BSP_DelayUs(unsigned us) { hw.us += us; }
void BSP_SleepMs(unsigned ms) { hw.us += ms * 1000; }
bool Telemetry_StopRequested(void)
{
    if (live() && hw.us - hw.on_at >= hw.stop_after) hw.stop_requested = true;
    return hw.stop_requested;
}

int I2C1_Read8(unsigned addr, unsigned reg)
{
    assert(addr == 0x66);
    assert(reg < 7);
    BSP_DelayUs(350);
    if (hw.link_down) return -1;
    if (reg == 2 && hw.test != STUCK_GO) hw.reg[2] &= ~2U;
    if (reg == 5 && hw.test == OCP && injecting()) hw.reg[5] |= 2;
    if (injecting()) {
        if (reg == 2 && hw.test == CTRL_DRIFT) return 0x41;
        if (reg == 1 && hw.test == REF_DRIFT) return 145;
        if (reg == 4 && hw.test == ILIM_DRIFT) return 0x3f;
    }
    return (int)hw.reg[reg];
}

bool I2C1_Write8(unsigned addr, unsigned reg, unsigned value)
{
    assert(addr == 0x66);
    BSP_DelayUs(300);
    hw.writes++;
    assert(reg <= 2 || reg == 4);
    if (hw.link_down) return false;
    if (reg == 4) assert(value == (hw.reg[4] & ~7U));
    if (reg == 2) {
        assert(value == 0x44 || value == 0x46 || value == 0x45);
        if (value & 2) {
            assert(!live() && hw.reg[0] == 4 && hw.reg[1] == 0x3e);
            hw.go = true;
            if (hw.test == REVERT_AFTER_GO) {
                hw.reg[0] = 7;
                hw.reg[1] = 145;
            }
        }
        if (value & 1) {
            assert(hw.reg[0] == 4 && hw.reg[1] == 62);
            assert(hw.go && hw.reg[2] == 0x44 && hw.reg[4] == 0x38);
            hw.enables++;
            assert(hw.enables == 1);
            hw.on_at = hw.us;
        } else if (live()) {
            hw.stops++;
            hw.off_at = hw.us;
            if (hw.test == OFF_BUS_LOST || (hw.test == RETRY_OFF && hw.stops == 1)) {
                hw.link_down = true;
                return false;
            }
        }
    }
    if (hw.test == ILIM_MISMATCH && reg == 4) return true;
    hw.reg[reg] = value;
    /* A lost final ACK does not imply that the power stage stayed off. */
    return !(hw.test == LOST_EN_ACK && live());
}

int I2C3_Read16(unsigned addr, unsigned reg)
{
    assert(addr == 0x40 || addr == 0x41);
    BSP_DelayUs(450);
    if (hw.test == SENSOR_LOST && injecting() && addr == 0x41) return -1;
    switch (reg) {
    case 0x3e: return 0x5449;
    case 0x3f: return hw.test == WRONG_SENSOR && addr == 0x41 ? 0 : 0xa080;
    case 0: return hw.test == BAD_CONFIG ? 0x4120 : 0x4127;
    case 1:
        if (!injecting()) return 0;
        if (addr == INA_INPUT && hw.test == INPUT_CURRENT) return 150;
        if (addr == INA_OUTPUT && hw.test == OUTPUT_CURRENT) return 500;
        if (addr == INA_OUTPUT && hw.test == REVERSE_CURRENT) return 65536 - 500;
        return 0;
    case 2:
        if (addr == 0x40) {
            if (hw.test == LOW_INPUT) return 5625;
            if (hw.test == HIGH_INPUT) return 10000;
            if (hw.test == INPUT_DROOP && injecting()) return 5500;
            return 7500; /* 12 V */
        }
        if (hw.test == OUTPUT_STILL_HIGH && hw.stops) return 3750;
        if (!live()) return hw.test == PREBIAS ? 1250 : 0;
        if (injecting() && hw.test == OVERVOLT) return 4375;
        if (injecting() && hw.test == UNDERVOLT) return 3125;
        /* The 25 ms startup grace must not reappear on elapsed timer wrap. */
        if (hw.test == WRAP_UNDERVOLT && hw.us - hw.on_at >= TIMER_PERIOD + 3000)
            return 3125;
        return 3750; /* 6 V */
    default: assert(0); return -1;
    }
}

void Telemetry_Sample(unsigned ms, unsigned vin, unsigned vout, int si, int so, unsigned status)
{
    (void)si; (void)so;
    if (hw.test == NORMAL || hw.test == PREVIOUS_14V || hw.test == TIMER_WRAP) {
        assert(vin == 12000 && vout == 6000 && status == 0);
        uint64_t expected = (hw.us - hw.on_at) / 1000;
        assert(ms + 6 >= expected && ms <= expected + 6);
        if (hw.reports) assert(ms > hw.last_ms && ms - hw.last_ms <= 115);
        else assert(ms >= 25 && ms <= 50);
        hw.last_ms = ms;
        hw.reports++;
    }
}

void Telemetry_Off(int ctrl, int vout, int status)
{
    (void)status;
    if (ctrl == 0x44 && vout == 0) hw.off_seen = true;
}

static void run(enum scenario test)
{
    const unsigned defaults[] = {4, 0x3e, 0x44, 0x85, 0x3f, 0, 1};
    memset(&hw, 0, sizeof hw);
    hw.test = test;
    hw.stop_after = 250000;
    if (test == CANCEL) hw.stop_after = 100000;
    if (test == NORMAL) hw.stop_after = 75000000;
    if (test == TIMER_WRAP || test == WRAP_UNDERVOLT)
        hw.stop_after = TIMER_PERIOD + 1000000;
    memcpy(hw.reg, defaults, sizeof defaults);
    if (test == BAD_PROTECTION) hw.reg[3] &= ~3U;
    if (test == LATCHED_FAULT) hw.reg[5] = 4;
    if (test == REF_MISMATCH) hw.reg[1]++;
    if (test == PREVIOUS_14V || test == REVERT_AFTER_GO) {
        hw.reg[0] = 7;
        hw.reg[1] = 145;
    }
    if (test == BAD_PG) hw.reg[5] = 1;
    const char *result = Power_Precheck();
    assert(!hw.writes);
    if (!result) result = Power_HoldCV6();
    printf("case %2d  %s\n", (int)test, result ? result : "OK");
    bool success = test == NORMAL || test == PREVIOUS_14V ||
                   test == CANCEL || test == TIMER_WRAP;
    assert((result == NULL) == success);
    if ((test > NORMAL && test <= STUCK_GO) || test == REVERT_AFTER_GO) {
        assert(!hw.enables && !live());
        return;
    }
    assert(hw.enables == 1 && hw.stops);
    assert(live() == (test == OFF_BUS_LOST || test == RETRY_OFF));
    uint64_t duration = hw.off_at - hw.on_at;
    if (success || test == OFF_BUS_LOST || test == RETRY_OFF || test == OUTPUT_STILL_HIGH) {
        assert(hw.stop_requested);
        if (!success) assert(!strcmp(result, "UNCONFIRMED"));
        else {
            assert(hw.off_seen);
            if (test != CANCEL) {
                assert(hw.reports);
                assert(hw.last_ms + 120 >= duration / 1000);
            }
        }
        assert(duration >= hw.stop_after && duration < hw.stop_after + 15000);
        if (test == RETRY_OFF) {
            hw.link_down = false;
            assert(Power_EnsureOff());
            assert(!live() && hw.off_seen && hw.enables == 1);
        }
    } else if (test == WRAP_UNDERVOLT) {
        assert(!hw.stop_requested && hw.off_seen);
        assert(!strcmp(result, "NOT_REGULATED"));
        assert(duration >= TIMER_PERIOD + 3000 && duration < TIMER_PERIOD + 23000);
    } else {
        if (test == CTRL_DRIFT) assert(!strcmp(result, "CTRL_CHANGED"));
        if (test == REF_DRIFT) assert(!strcmp(result, "REF_CHANGED"));
        if (test == ILIM_DRIFT) assert(!strcmp(result, "PROTECTION_CHANGED"));
        assert(!hw.stop_requested && duration < 150000);
    }
}

int main(void)
{
    for (int test = NORMAL; test <= RETRY_OFF; ++test) run((enum scenario)test);
    printf("Passed %d offline control cases\n", RETRY_OFF + 1);
    return 0;
}
