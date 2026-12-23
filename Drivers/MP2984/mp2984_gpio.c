#include "mp2984.h"
#include "stm32f412rx.h"

void MP2984_InitInterruptPin(void)
{
    GPIOC->MODER &= ~(3U << 20); /* PC10 INT, external pull-up */
    GPIOC->PUPDR &= ~(3U << 20);
}

bool MP2984_InterruptLow(void) { return !(GPIOC->IDR & (1U << 10)); }
