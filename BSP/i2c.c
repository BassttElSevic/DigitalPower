#include "i2c.h"
#include "pins.h"
#include "bsp.h"
#include "mp2984.h"

static void bus_init(I2C_TypeDef *b)
{
    b->CR1 = I2C_CR1_SWRST;
    b->CR1 = 0;
    b->CR2 = BSP_APB1_HZ / 1000000U;
    b->CCR = BSP_APB1_HZ / 200000U;   /* 24 MHz, 100 kHz standard mode */
    b->TRISE = BSP_APB1_HZ / 1000000U + 1;
    b->CR1 = I2C_CR1_PE;
}

void I2C_Init(void)
{
    const unsigned mask = RCC_APB1ENR_I2C1EN | RCC_APB1ENR_I2C3EN;
    RCC->APB1ENR |= mask;
    RCC->APB1RSTR |= RCC_APB1RSTR_I2C1RST | RCC_APB1RSTR_I2C3RST;
    RCC->APB1RSTR &= ~(RCC_APB1RSTR_I2C1RST | RCC_APB1RSTR_I2C3RST);
    GPIOC->MODER &= ~(3U << 20); /* PC10 INT, external pull-up */
    GPIOC->PUPDR &= ~(3U << 20);
    BSP_PinAF(GPIOB, 8, 4, true);  /* U1 SCL / SDA */
    BSP_PinAF(GPIOB, 9, 4, true);
    BSP_PinAF(GPIOA, 8, 4, true);  /* U3/U18/U19 SCL0 / SDA0 */
    BSP_PinAF(GPIOC, 9, 4, true);
    bus_init(I2C1);
    bus_init(I2C3);
}

bool MP2984_InterruptLow(void) { return !(GPIOC->IDR & (1U << 10)); }

static bool ready(I2C_TypeDef *b)
{
    unsigned start = BSP_Micros();
    while ((b->SR2 & I2C_SR2_BUSY) || (b->CR1 & I2C_CR1_STOP))
        if (BSP_Micros() - start > 1500) return false;
    return true;
}

static bool wait_flag(I2C_TypeDef *b, unsigned flag)
{
    unsigned start = BSP_Micros();
    do {
        unsigned sr = b->SR1;
        if (sr & (I2C_SR1_BERR | I2C_SR1_ARLO | I2C_SR1_AF | I2C_SR1_OVR)) return false;
        if (sr & flag) return true;
    } while (BSP_Micros() - start < 1500);
    return false;
}

static int error(I2C_TypeDef *b)
{
    if (b->SR2 & I2C_SR2_MSL) b->CR1 |= I2C_CR1_STOP;
    BSP_DelayUs(50);
    bus_init(b);
    return -1;
}

static bool select_reg(I2C_TypeDef *b, unsigned addr, unsigned reg)
{
    if (!ready(b)) return false;
    b->CR1 = I2C_CR1_PE | I2C_CR1_ACK | I2C_CR1_START;
    if (!wait_flag(b, I2C_SR1_SB)) return false;
    b->DR = addr << 1;
    if (!wait_flag(b, I2C_SR1_ADDR)) return false;
    (void)b->SR2;
    if (!wait_flag(b, I2C_SR1_TXE)) return false;
    b->DR = reg;
    return wait_flag(b, I2C_SR1_BTF);
}

static int read_reg(I2C_TypeDef *b, unsigned addr, unsigned reg, bool two)
{
    if (!select_reg(b, addr, reg)) return error(b);
    b->CR1 |= I2C_CR1_START;
    if (!wait_flag(b, I2C_SR1_SB)) return error(b);
    b->DR = (addr << 1) | 1;
    if (!wait_flag(b, I2C_SR1_ADDR)) return error(b);
    /* Do not let a context switch separate ADDR clearing from one-byte STOP.
       No interrupts are masked during the slow bus waits. */
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    b->CR1 = I2C_CR1_PE | (two ? I2C_CR1_POS : 0U);
    (void)b->SR2;
    if (!two) b->CR1 |= I2C_CR1_STOP;
    __set_PRIMASK(primask);
    if (two) {
        if (!wait_flag(b, I2C_SR1_BTF)) return error(b);
        b->CR1 |= I2C_CR1_STOP;
    }
    if (!two && !wait_flag(b, I2C_SR1_RXNE)) return error(b);
    unsigned value = b->DR;
    if (two) value = (value << 8) | b->DR;
    return (int)value;
}

int I2C3_Read16(unsigned addr, unsigned reg) { return read_reg(I2C3, addr, reg, true); }
int I2C1_Read8(unsigned addr, unsigned reg) { return read_reg(I2C1, addr, reg, false); }

bool I2C1_Write8(unsigned addr, unsigned reg, unsigned value)
{
    if (!select_reg(I2C1, addr, reg)) goto fail;
    I2C1->DR = value;
    if (!wait_flag(I2C1, I2C_SR1_BTF)) goto fail;
    I2C1->CR1 |= I2C_CR1_STOP;
    if (!ready(I2C1)) goto fail;
    return true;
fail:
    error(I2C1);
    return false;
}

