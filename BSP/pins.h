#pragma once
#include "stm32f412rx.h"
#include <stdbool.h>

static inline void BSP_PinAF(GPIO_TypeDef *port, unsigned pin, unsigned af, bool open_drain)
{
    unsigned shift = 4 * (pin % 8);
    if (open_drain) port->OTYPER |= 1U << pin;
    else port->OTYPER &= ~(1U << pin);
    port->PUPDR &= ~(3U << (pin * 2));
    port->AFR[pin/8] = (port->AFR[pin/8] & ~(15U << shift)) | (af << shift);
    port->MODER = (port->MODER & ~(3U << (pin * 2))) | (2U << (pin * 2));
}
