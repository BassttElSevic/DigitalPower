#include "stm32f412rx.h"
#include "FreeRTOS.h"
#include "task.h"

int main(void);

extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;
void Reset_Handler(void);
void USART1_IRQHandler(void);
#if WITH_LCD
void DMA1_Stream4_IRQHandler(void);
#endif
void vPortSVCHandler(void);
void xPortPendSVHandler(void);
void xPortSysTickHandler(void);

__attribute__((section(".isr_vector"), used))
const uintptr_t vectors[16 + FMPI2C1_ER_IRQn + 1] = {
    [0] = (uintptr_t)&_estack, [1] = (uintptr_t)Reset_Handler,
    [2 ... 10] = (uintptr_t)System_Halt,
    [11] = (uintptr_t)vPortSVCHandler,
    [12 ... 13] = (uintptr_t)System_Halt,
    [14] = (uintptr_t)xPortPendSVHandler,
    [15] = (uintptr_t)xPortSysTickHandler,
#if WITH_LCD
    [16 ... 16 + DMA1_Stream4_IRQn - 1] = (uintptr_t)System_Halt,
    [16 + DMA1_Stream4_IRQn] = (uintptr_t)DMA1_Stream4_IRQHandler,
    [16 + DMA1_Stream4_IRQn + 1 ... 16 + USART1_IRQn - 1] = (uintptr_t)System_Halt,
#else
    [16 ... 16 + USART1_IRQn - 1] = (uintptr_t)System_Halt,
#endif
    [16 + USART1_IRQn] = (uintptr_t)USART1_IRQHandler,
    [16 + USART1_IRQn + 1 ... 16 + FMPI2C1_ER_IRQn] = (uintptr_t)System_Halt
};

void System_Halt(void)
{
    __disable_irq();
    for (;;) __WFI();
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    System_Halt();
}

void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack, uint32_t *size)
{
    static StaticTask_t idle;
    static StackType_t memory[configMINIMAL_STACK_SIZE];
    *tcb = &idle;
    *stack = memory;
    *size = configMINIMAL_STACK_SIZE;
}

void vApplicationIdleHook(void) { __WFI(); }

void Reset_Handler(void)
{
    __disable_irq();
    SCB->VTOR = (uint32_t)vectors;
    SCB->CPACR |= 0xfUL << 20;
    SysTick->CTRL = 0;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
    for (unsigned i = 0; i < 4; ++i) {
        NVIC->ICER[i] = UINT32_MAX;
        NVIC->ICPR[i] = UINT32_MAX;
    }
    NVIC_SetPriorityGrouping(0);
    __set_BASEPRI(0);
    __DSB();
    __ISB();
    uint32_t *src = &_sidata;
    for (uint32_t *p = &_sdata; p < &_edata; ++p) *p = *src++;
    for (uint32_t *p = &_sbss; p < &_ebss; ++p) *p = 0;

    (void)main();
    System_Halt();
}
