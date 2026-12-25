#pragma once
#include <stdint.h>

#define configUSE_PREEMPTION                1
#define configCPU_CLOCK_HZ                  48000000UL
#define configTICK_RATE_HZ                  1000U
#define configMAX_PRIORITIES                6
#define configMINIMAL_STACK_SIZE            160
#define configMAX_TASK_NAME_LEN             16
#define configSUPPORT_STATIC_ALLOCATION     1
#define configSUPPORT_DYNAMIC_ALLOCATION    0
#define configCHECK_FOR_STACK_OVERFLOW      2
#define configUSE_IDLE_HOOK                 1
#define configUSE_TICK_HOOK                 0
#define configUSE_16_BIT_TICKS              0
#define configUSE_MUTEXES                   0
#define configUSE_CO_ROUTINES               0
#define configUSE_TIMERS                    0
#define configPRIO_BITS                     4
#define configKERNEL_INTERRUPT_PRIORITY     (15U << 4)
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (5U << 4)
#define INCLUDE_vTaskSuspend                1
#define INCLUDE_vTaskDelay                  1
#define INCLUDE_vTaskDelayUntil             1
#define INCLUDE_xTaskGetCurrentTaskHandle   1

void System_Halt(void) __attribute__((noreturn));
#define configASSERT(x) do { if (!(x)) System_Halt(); } while (0)
