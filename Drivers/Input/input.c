#include "input.h"
#include "input_gpio.h"

enum { KEY_COUNT = 4, DEBOUNCE_SAMPLES = 10 };

static uint8_t held;
static uint8_t changes[KEY_COUNT];
static uint8_t last_ab;
static int8_t motion;

static uint8_t encoder_ab(InputPins pins)
{
    /* A = PA6 (high bit), B = PA4 (low bit). */
    return ((pins.a >> 5) & 2u) | ((pins.a >> 4) & 1u);
}

static int8_t decode(uint8_t ab)
{
    /* ALPS EC11L1525G01, 15 pulses and 30 detents per revolution.
       CW path 11 -> 01 -> 00 -> 10 -> 11. A two-bit jump loses phase. */
    static const int8_t transition[4][4] = {
        { 0, -1,  1,  0},
        { 1,  0,  0, -1},
        {-1,  0,  0,  1},
        { 0,  1, -1,  0}
    };
    if (ab == last_ab) return 0;
    if ((ab ^ last_ab) == 3u) motion = 0;
    else motion += transition[last_ab][ab];
    last_ab = ab;

    /* Commit only at a detent. Backtracking cancels contact bounce, and
       an incomplete step at startup or after a missed edge is discarded. */
    if (ab != 0 && ab != 3) return 0;
    int8_t step = motion == 2 ? 1 : motion == -2 ? -1 : 0;
    motion = 0;
    return step;
}

void Input_Init(void)
{
    Input_GPIOInit();
    held = 0;
    for (unsigned i = 0; i < KEY_COUNT; ++i) changes[i] = 0;
    last_ab = encoder_ab(Input_ReadPins());
    motion = 0;
}

InputEvent_t Input_Scan(void)
{
    InputPins pins = Input_ReadPins();
    const uint8_t down =
        ((pins.a & (1u << 7)) ? 0 : INPUT_KEY1) |
        ((pins.c & (1u << 4)) ? 0 : INPUT_KEY2) |
        ((pins.c & (1u << 5)) ? 0 : INPUT_KEY3) |
        ((pins.a & (1u << 5)) ? 0 : INPUT_ENCODER);
    uint8_t previous = held;
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        uint8_t bit = 1u << i;
        if (!((down ^ held) & bit)) {
            changes[i] = 0;
        } else if (++changes[i] == DEBOUNCE_SAMPLES) {
            held ^= bit;
            changes[i] = 0;
        }
    }
    return (InputEvent_t){
        .pressed = held & ~previous,
        .released = previous & ~held,
        .held = held,
        .delta = decode(encoder_ab(pins))
    };
}
