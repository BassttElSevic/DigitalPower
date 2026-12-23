#include "input_gpio.h"
#include "stm32f412rx.h"

void Input_GPIOInit(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;
    /* PA4..7 and PC4..5 have external 10 kOhm pull-ups (R39..44). */
    const uint32_t mask_a = 0xffu << (2 * 4);
    const uint32_t mask_c = 0x0fu << (2 * 4);
    GPIOA->MODER &= ~mask_a;
    GPIOA->PUPDR &= ~mask_a;
    GPIOC->MODER &= ~mask_c;
    GPIOC->PUPDR &= ~mask_c;
}

InputPins Input_ReadPins(void)
{
    InputPins pins;
    pins.a = GPIOA->IDR;
    pins.c = GPIOC->IDR;
    return pins;
}
