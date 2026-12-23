#include "lcd_spi.h"
#include "bsp.h"
#include "pins.h"

_Static_assert(BSP_APB1_HZ == 24000000U, "Check SPI2 divider for display");

/* U15 on 2026-12-22. BL (pin 8) is tied to 3V3, not a GPIO. */
enum { RESET_PIN = 6, DC_PIN = 7, CS_PIN = 8, SCK_PIN = 13, MOSI_PIN = 15 };

static void control(unsigned pin, bool high)
{
    GPIOC->BSRR = 1UL << (pin + (high ? 0U : 16U));
}

void LCD_WaitMs(unsigned ms)
{
    /* The first tick may be imminent. Allow a full reset/sleep-out interval. */
    BSP_SleepMs(ms + 1U);
}

static void spi_pin(unsigned n)
{
    GPIOB->OSPEEDR = (GPIOB->OSPEEDR & ~(3UL << (2*n))) | (2UL << (2*n));
    BSP_PinAF(GPIOB, n, 5U, false);
}

void LCD_BusInit(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
    RCC->APB1ENR |= RCC_APB1ENR_SPI2EN;
    (void)RCC->APB1ENR;
    RCC->APB1RSTR |= RCC_APB1RSTR_SPI2RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_SPI2RST;
    control(CS_PIN, true);
    control(DC_PIN, true);
    control(RESET_PIN, false);
    for (unsigned n = RESET_PIN; n <= CS_PIN; ++n) {
        GPIOC->OTYPER &= ~(1UL << n);
        GPIOC->PUPDR &= ~(3UL << (2*n));
        GPIOC->MODER = (GPIOC->MODER & ~(3UL << (2*n))) | (1UL << (2*n));
    }
    spi_pin(SCK_PIN);
    spi_pin(MOSI_PIN);
    /* SPI2 TX only. Mode 0, MSB first, PCLK1 / 4 = 6 MHz. */
    SPI2->CR1 = SPI_CR1_BIDIMODE | SPI_CR1_BIDIOE | SPI_CR1_MSTR |
                SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_BR_0;
    SPI2->CR1 |= SPI_CR1_SPE;
    LCD_WaitMs(100);
    control(RESET_PIN, true);
    LCD_WaitMs(100);
}

static bool wait_for(uint32_t mask, uint32_t value)
{
    uint32_t start = BSP_Micros();
    while ((SPI2->SR & mask) != value) {
        if (BSP_Micros() - start >= 1000U)
            return (SPI2->SR & mask) == value;
    }
    return true;
}

bool LCD_BusWrite(bool data, const uint8_t *bytes, size_t length)
{
    control(DC_PIN, data);
    control(CS_PIN, false);
    bool ok = true;
    for (size_t i = 0; i < length; ++i) {
        if (!wait_for(SPI_SR_TXE, SPI_SR_TXE)) {
            ok = false;
            break;
        }
        SPI2->DR = bytes[i];
    }
    /* Keep DC and CS stable until the shift register has drained. */
    ok = ok && wait_for(SPI_SR_TXE | SPI_SR_BSY, SPI_SR_TXE);
    control(CS_PIN, true);
    return ok;
}
