#ifndef BSP_RTOS_FREERTOS_CONFIG_H
#define BSP_RTOS_FREERTOS_CONFIG_H

#include <stdint.h>

#ifdef KEEL_FREERTOS_PORT_ARM_CM0
#include "system_at32l021.h"
#endif

#include "core/err.h"
#include "core/types.h"

CORE_NORETURN void bsp_fatal(err_t err);

/* clang-format off */
/* Reason: FreeRTOS kernel V11.3.3 LTS configuration macros */
#define configUSE_PREEMPTION                    1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configTICK_RATE_HZ                      ((TickType_t)1000)
#define configMAX_PRIORITIES                    5
#define configMAX_TASK_NAME_LEN                 16
#define configTICK_TYPE_WIDTH_IN_BITS           TICK_TYPE_WIDTH_32_BITS
#define configIDLE_SHOULD_YIELD                 1
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             0
#define configUSE_COUNTING_SEMAPHORES           1
#define configQUEUE_REGISTRY_SIZE               0

/* Compile-time static allocation only (zero dynamic heap) */
#define configSUPPORT_STATIC_ALLOCATION         1
#define configSUPPORT_DYNAMIC_ALLOCATION        0

#define configUSE_CO_ROUTINES                   0
#define configUSE_TIMERS                        0

#define INCLUDE_vTaskPrioritySet                0
#define INCLUDE_uxTaskPriorityGet               0
#define INCLUDE_vTaskDelete                     1
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_xTaskGetSchedulerState          1

#ifdef KEEL_FREERTOS_PORT_ARM_CM0
#define configCPU_CLOCK_HZ                      ((unsigned long)system_core_clock)
#define configMINIMAL_STACK_SIZE                ((unsigned short)96)
#define configCHECK_FOR_STACK_OVERFLOW          2
#define configENABLE_MPU                        0
#define configENABLE_FPU                        0
#define configENABLE_TRUSTZONE                  0

/* Map SVC and PendSV directly; rename FreeRTOS SysTick so bsp/mcu/at32l021/time.c owns the vector */
#define vPortSVCHandler                         SVC_Handler
#define xPortPendSVHandler                      PendSV_Handler
#define SysTick_Handler                         freertos_systick_handler
#elif defined(KEEL_FREERTOS_PORT_POSIX)
#define configCPU_CLOCK_HZ                      ((unsigned long)1000000)
#define configMINIMAL_STACK_SIZE                ((unsigned short)128)
#define configCHECK_FOR_STACK_OVERFLOW          0
#else
#error "Unknown FreeRTOS port"
#endif

#define configASSERT(x)                         \
    do                                          \
    {                                           \
        if ((x) == 0)                           \
        {                                       \
            bsp_fatal(ERR_FAIL);                \
        }                                       \
    } while (0)
/* clang-format on */

#endif /* BSP_RTOS_FREERTOS_CONFIG_H */
