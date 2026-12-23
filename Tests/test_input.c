#include <assert.h>
#include <stdio.h>
#include "input.h"
#include "input_gpio.h"

static InputPins pins;
void Input_GPIOInit(void) {}
InputPins Input_ReadPins(void) { return pins; }

static void set_ab(unsigned ab)
{
    pins.a &= ~((1u << 6) | (1u << 4));
    if (ab & 2) pins.a |= 1u << 6;
    if (ab & 1) pins.a |= 1u << 4;
}

static void init(unsigned ab)
{
    pins = (InputPins){ 0xffff, 0xffff };
    set_ab(ab);
    Input_Init();
}

static void expect(unsigned pressed, unsigned released, unsigned held, int delta)
{
    InputEvent_t e = Input_Scan();
    assert(e.pressed == pressed && e.released == released);
    assert(e.held == held && e.delta == delta);
}

static void stable(unsigned count, unsigned held)
{
    for (unsigned i = 0; i < count; ++i) expect(0, 0, held, 0);
}

static void button(uint32_t *port, unsigned bit, unsigned key)
{
    init(3);
    *port &= ~(1u << bit);
    stable(9, 0);
    *port |= 1u << bit;
    stable(1, 0);
    *port &= ~(1u << bit);
    stable(9, 0);
    expect(key, 0, key, 0);
    stable(2000, key);
    *port |= 1u << bit;
    stable(9, key);
    *port &= ~(1u << bit);
    stable(1, key);
    *port |= 1u << bit;
    stable(9, key);
    expect(0, key, 0, 0);
}

static void edge(unsigned ab, int delta)
{
    set_ab(ab);
    expect(0, 0, 0, delta);
}

int main(void)
{
    button(&pins.a, 7, INPUT_KEY1);
    button(&pins.c, 4, INPUT_KEY2);
    button(&pins.c, 5, INPUT_KEY3);
    button(&pins.a, 5, INPUT_ENCODER);

    /* SW4 can be turned while pressed, even with other buttons active. */
    init(3);
    pins.a &= ~(1u << 5);
    stable(3, 0);
    pins.c &= ~((1u << 4) | (1u << 5));
    stable(5, 0);
    edge(1, 0);
    set_ab(0);
    expect(INPUT_ENCODER, 0, INPUT_ENCODER, 1);
    set_ab(2);
    stable(2, INPUT_ENCODER);
    set_ab(3);
    expect(INPUT_KEY2 | INPUT_KEY3, 0, INPUT_KEY2 | INPUT_KEY3 | INPUT_ENCODER, 1);

    init(3);
    for (int i = 0; i < 15; ++i) {
        edge(1, 0); edge(0, 1); edge(2, 0); edge(3, 1);
    }
    for (int i = 0; i < 15; ++i) {
        edge(2, 0); edge(0, -1); edge(1, 0); edge(3, -1);
    }

    /* Chatter, reversal, missed edge, then resynchronization. */
    edge(1, 0); edge(3, 0); edge(1, 0); edge(0, 1);
    edge(1, 0); edge(0, 0); edge(3, 0);
    edge(1, 0); edge(2, 0); edge(0, 0); edge(2, 0); edge(3, 1);
    init(1);
    edge(0, 0); edge(1, 0); edge(3, -1);
    puts("PASS: 4 active-low switches, simultaneous motion, 30 detents each way, bounce and missed phases");
    return 0;
}
