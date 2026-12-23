#include "bsp.h"
#include "pins.h"
#include "uart.h"

void UART_Init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    RCC->APB2RSTR |= RCC_APB2RSTR_USART1RST;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_USART1RST;
    BSP_PinAF(GPIOA, 9, 7, false);
    BSP_PinAF(GPIOA, 10, 7, false);
    USART1->BRR = (BSP_APB2_HZ + 57600U) / 115200U;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;
    NVIC_SetPriority(USART1_IRQn, 6);
    NVIC_EnableIRQ(USART1_IRQn);
}

bool UART_SendByte(uint8_t byte)
{
    uint32_t start = BSP_Micros();
    while (!(USART1->SR & USART_SR_TXE))
        if (BSP_Micros() - start > 300) return false;
    USART1->DR = byte;
    return true;
}

bool UART_SendString(const char *text)
{
    while (*text) if (!UART_SendByte(*text++)) return false;
    return true;
}

bool UART_SendUInt(uint32_t value)
{
    char buf[10];
    unsigned n = 0;
    do { buf[n++] = '0' + value % 10; value /= 10; } while (value);
    while (n) if (!UART_SendByte(buf[--n])) return false;
    return true;
}

bool UART_SendInt(int32_t value)
{
    if (value < 0 && !UART_SendByte('-')) return false;
    return UART_SendUInt(value < 0 ? 0U - (uint32_t)value : (uint32_t)value);
}

#define UART_ERRORS (USART_SR_ORE | USART_SR_FE | USART_SR_NE | USART_SR_PE)
/* Single ISR producer and one task consumer. Overflow is a sticky stop request. */
enum { RX_SIZE = 32 };
static volatile uint8_t rx[RX_SIZE], head, tail;
static volatile bool fault;

void USART1_IRQHandler(void)
{
    uint32_t sr = USART1->SR;
    uint8_t data = USART1->DR;
    uint8_t next = (head + 1) % RX_SIZE;
    if ((sr & UART_ERRORS) || next == tail) {
        fault = true;
    } else if (sr & USART_SR_RXNE) {
        rx[head] = data;
        head = next;
    }
}

bool UART_Pending(void) { return fault || head != tail; }

void UART_FlushRx(void)
{
    NVIC_DisableIRQ(USART1_IRQn);
    (void)USART1->SR;
    (void)USART1->DR;
    tail = head;
    fault = false;
    NVIC_ClearPendingIRQ(USART1_IRQn);
    NVIC_EnableIRQ(USART1_IRQn);
}

bool UART_ReadByte(uint8_t *byte, unsigned timeout_ms)
{
    uint32_t start = BSP_Micros();
    while (!UART_Pending()) {
        if (BSP_Micros() - start >= timeout_ms * 1000U) return false;
        BSP_SleepMs(1);
    }
    if (fault) return false;
    *byte = rx[tail];
    tail = (tail + 1) % RX_SIZE;
    return true;
}
