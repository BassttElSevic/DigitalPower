#include "bsp.h"
#include "uart.h"
#include "stm32f412rx.h"
#include "FreeRTOS.h"
#include "task.h"

_Static_assert(configCPU_CLOCK_HZ == BSP_SYS_HZ, "RTOS clock mismatch");
static void init_clock(void)
{
    /* Same clock tree after ROM GO and normal startup. HSI / 16 * 192 / 4. */
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY)) {}
    RCC->CFGR &= ~RCC_CFGR_SW;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {}
    RCC->CR &= ~RCC_CR_PLLON;
    while (RCC->CR & RCC_CR_PLLRDY) {}
    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_2WS;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_2WS) {}
    RCC->PLLCFGR = 16U | (192U << RCC_PLLCFGR_PLLN_Pos) | RCC_PLLCFGR_PLLP_0 |
                   (4U << RCC_PLLCFGR_PLLQ_Pos) | (2U << RCC_PLLCFGR_PLLR_Pos);
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {}
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2 |
                               RCC_CFGR_SW)) | RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {}
}

void BSP_Init(void)
{
    init_clock();
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM5EN;
    RCC->APB1RSTR |= RCC_APB1RSTR_TIM5RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_TIM5RST;
    TIM5->PSC = 2 * BSP_APB1_HZ / 1000000U - 1;
    TIM5->ARR = UINT32_MAX;
    TIM5->EGR = TIM_EGR_UG;
    TIM5->CR1 = TIM_CR1_CEN;
    UART_Init();
}

uint32_t BSP_Micros(void) { return TIM5->CNT; }

void BSP_DelayUs(uint32_t us)
{
    uint32_t start = BSP_Micros();
    while (BSP_Micros() - start < us) {}
}

/* Task context only. Use the hardware counter for minimum-duration delays. */
void BSP_SleepMs(unsigned ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }
