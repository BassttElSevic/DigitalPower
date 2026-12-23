#pragma once
#include <stdint.h>

/* SW3/SW5/SW6 from left to right, plus SW4's independent push contact. */
enum {
    INPUT_KEY1    = 1u << 0,
    INPUT_KEY2    = 1u << 1,
    INPUT_KEY3    = 1u << 2,
    INPUT_ENCODER = 1u << 3
};

typedef struct {
    uint8_t pressed;  /* Newly debounced down edges, bit mask. */
    uint8_t released; /* Newly debounced up edges, bit mask. */
    uint8_t held;     /* Current debounced state, including pressed. */
    int8_t delta;     /* +1 CW, -1 CCW, 0 if no detent was reached. */
} InputEvent_t;

/* One owner. Call once at startup, then scan every 1 ms, including while held.
   The returned event may include multiple buttons and motion in the same tick. */
void Input_Init(void);
InputEvent_t Input_Scan(void);
