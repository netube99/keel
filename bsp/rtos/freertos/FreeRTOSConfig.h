#ifndef BSP_RTOS_FREERTOS_CONFIG_H
#define BSP_RTOS_FREERTOS_CONFIG_H

#include <stdint.h>

#include "bsp/keel_bsp.h"
#include "core/assert.h"
#include "core/err.h"
#include "core/types.h"

#if defined(__has_include)
#if __has_include("freertos_port_cfg.h")
#include "freertos_port_cfg.h"
#endif
#endif

/* clang-format off */
/* Reason: FreeRTOS kernel configuration macros */
#ifndef configUSE_PREEMPTION
#define configUSE_PREEMPTION                    1
#endif
#ifndef configUSE_PORT_OPTIMISED_TASK_SELECTION
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#endif
#ifndef configUSE_IDLE_HOOK
#define configUSE_IDLE_HOOK                     0
#endif
#ifndef configUSE_TICK_HOOK
#define configUSE_TICK_HOOK                     1
#endif
#ifndef configUSE_TICKLESS_IDLE
#define configUSE_TICKLESS_IDLE                 0
#endif
#ifndef configTICK_RATE_HZ
#define configTICK_RATE_HZ                      ((TickType_t)1000)
#endif
#ifndef configMAX_PRIORITIES
#define configMAX_PRIORITIES                    6
#endif
#ifndef configMAX_TASK_NAME_LEN
#define configMAX_TASK_NAME_LEN                 16
#endif
#define configTICK_TYPE_WIDTH_IN_BITS           TICK_TYPE_WIDTH_32_BITS
#ifndef configIDLE_SHOULD_YIELD
#define configIDLE_SHOULD_YIELD                 1
#endif
#ifndef configUSE_MUTEXES
#define configUSE_MUTEXES                       1
#endif
#ifndef configUSE_RECURSIVE_MUTEXES
#define configUSE_RECURSIVE_MUTEXES             0
#endif
#ifndef configUSE_COUNTING_SEMAPHORES
#define configUSE_COUNTING_SEMAPHORES           1
#endif
#ifndef configQUEUE_REGISTRY_SIZE
#define configQUEUE_REGISTRY_SIZE               0
#endif

/* Compile-time static allocation only (zero dynamic heap) */
#define configSUPPORT_STATIC_ALLOCATION         1
#define configSUPPORT_DYNAMIC_ALLOCATION        0

#define configUSE_CO_ROUTINES                   0
#ifndef configUSE_TIMERS
#define configUSE_TIMERS                        0
#endif

#ifndef INCLUDE_vTaskPrioritySet
#define INCLUDE_vTaskPrioritySet                0
#endif
#ifndef INCLUDE_uxTaskPriorityGet
#define INCLUDE_uxTaskPriorityGet               0
#endif
#ifndef INCLUDE_vTaskDelete
#define INCLUDE_vTaskDelete                     1
#endif
#ifndef INCLUDE_vTaskSuspend
#define INCLUDE_vTaskSuspend                    1
#endif
#ifndef INCLUDE_vTaskDelayUntil
#define INCLUDE_vTaskDelayUntil                 1
#endif
#ifndef INCLUDE_vTaskDelay
#define INCLUDE_vTaskDelay                      1
#endif
#define INCLUDE_xTaskGetSchedulerState          1
#ifndef INCLUDE_uxTaskGetStackHighWaterMark
#define INCLUDE_uxTaskGetStackHighWaterMark     1
#endif

#if defined(KEEL_FREERTOS_PORT_POSIX)
#ifndef configCPU_CLOCK_HZ
#define configCPU_CLOCK_HZ                      ((unsigned long)1000000)
#endif
#ifndef configMINIMAL_STACK_SIZE
#define configMINIMAL_STACK_SIZE                ((unsigned short)128)
#endif
#ifndef configCHECK_FOR_STACK_OVERFLOW
#define configCHECK_FOR_STACK_OVERFLOW          0
#endif
#elif defined(KEEL_FREERTOS_PORT_ARM_CM0) || defined(KEEL_FREERTOS_PORT_CUSTOM)
#ifndef configCPU_CLOCK_HZ
#define configCPU_CLOCK_HZ                      ((unsigned long)keel_bsp_cpu_clock_hz())
#endif
#ifndef configMINIMAL_STACK_SIZE
#define configMINIMAL_STACK_SIZE                ((unsigned short)128)
#endif
#ifndef configCHECK_FOR_STACK_OVERFLOW
#define configCHECK_FOR_STACK_OVERFLOW          2
#endif
#ifndef configENABLE_MPU
#define configENABLE_MPU                        0
#endif
#ifndef configENABLE_FPU
#define configENABLE_FPU                        0
#endif
#ifndef configENABLE_TRUSTZONE
#define configENABLE_TRUSTZONE                  0
#endif
#else
#error "Unknown FreeRTOS port: define KEEL_FREERTOS_PORT_POSIX, KEEL_FREERTOS_PORT_ARM_CM0, or KEEL_FREERTOS_PORT_CUSTOM"
#endif

#if (configUSE_TIMERS == 1)
#ifndef configTIMER_TASK_PRIORITY
#define configTIMER_TASK_PRIORITY               2
#endif
#ifndef configTIMER_QUEUE_LENGTH
#define configTIMER_QUEUE_LENGTH                8
#endif
#ifndef configTIMER_TASK_STACK_DEPTH
#define configTIMER_TASK_STACK_DEPTH            configMINIMAL_STACK_SIZE
#endif
#endif

#define configASSERT(x)                         KEEL_ASSERT((x) != 0)
/* clang-format on */

#endif /* BSP_RTOS_FREERTOS_CONFIG_H */
