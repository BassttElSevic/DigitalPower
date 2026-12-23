#include "ws2812b.h"
#include "stm32f412rx.h"
#include "bsp.h"
#include "pins.h"

_Static_assert(BSP_APB1_HZ * 2U == 48000000U, "Recalculate TIM2 bit timing");

/* Single writer, DMA-accessible SRAM, never a task's temporary stack frame. */
static uint32_t pwm[WS_WORDS];
static uint32_t low_since;

void WS2812_Init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_DMA1EN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    (void)RCC->APB1ENR;
    RCC->APB1RSTR |= RCC_APB1RSTR_TIM2RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_TIM2RST;
    TIM2->ARR = WS_PERIOD - 1U;
    TIM2->CCMR2 = (6U << TIM_CCMR2_OC4M_Pos) | TIM_CCMR2_OC4PE;
    TIM2->CCR4 = 0;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CCER = TIM_CCER_CC4E;
    TIM2->CR1 = TIM_CR1_CEN;

    /* PA3 AF1 TIM2_CH4. Preserve all unrelated GPIO and DMA settings. */
    GPIOA->OSPEEDR = (GPIOA->OSPEEDR & ~(3U << 6)) | (2U << 6);
    BSP_PinAF(GPIOA, 3, 1, false);
    low_since = BSP_Micros();
}

bool WS2812_Send(const uint32_t rgb[LED_COUNT])
{
    /* TIM2_UP uses DMA1 stream 1, channel 3. No IRQ masking or SysTick access. */
    DMA_Stream_TypeDef *stream = DMA1_Stream1;
    uint32_t start = BSP_Micros();
    stream->CR &= ~DMA_SxCR_EN;
    while (stream->CR & DMA_SxCR_EN)
        if (BSP_Micros() - start >= 50U) return false;

    WS2812_Encode(rgb, pwm);
    DMA1->LIFCR = DMA_LIFCR_CTCIF1 | DMA_LIFCR_CHTIF1 | DMA_LIFCR_CTEIF1 |
                  DMA_LIFCR_CDMEIF1 | DMA_LIFCR_CFEIF1;
    stream->PAR = (uint32_t)&TIM2->CCR4;
    stream->M0AR = (uint32_t)pwm;
    stream->NDTR = WS_WORDS;
    stream->FCR = 0;
    /* Usually already idle for ~10 ms. Also allow back-to-back LED_Show(). */
    while (BSP_Micros() - low_since < 350U) {}
    __DMB();
    stream->CR = (3U << DMA_SxCR_CHSEL_Pos) | DMA_SxCR_PL_1 | DMA_SxCR_MINC |
                 DMA_SxCR_MSIZE_1 | DMA_SxCR_PSIZE_1 | DMA_SxCR_DIR_0 | DMA_SxCR_EN;
    TIM2->DIER = TIM_DIER_UDE;
    start = BSP_Micros();
    const uint32_t errors = DMA_LISR_TEIF1 | DMA_LISR_DMEIF1;
    uint32_t status;
    do {
        status = DMA1->LISR;
        if (status & (DMA_LISR_TCIF1 | errors)) break;
    } while (BSP_Micros() - start < 300U);
    TIM2->DIER = 0;
    status = DMA1->LISR; /* A preempting task could have delayed the poll. */
    stream->CR &= ~DMA_SxCR_EN;
    TIM2->CCR4 = 0;
    low_since = BSP_Micros();
    return (status & DMA_LISR_TCIF1) && !(status & errors);
}
