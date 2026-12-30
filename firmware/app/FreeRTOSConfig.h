/* FreeRTOS configuration for the flight-recorder application.
 *
 * Clock note: configCPU_CLOCK_HZ is 216 MHz because the Renode
 * STM32F746 platform declares systickFrequency 216 MHz (see
 * docs/spikes.md, spike S2). Simulated value, labelled as such.
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#define configCPU_CLOCK_HZ              216000000UL
#define configTICK_RATE_HZ              1000
#define configUSE_PREEMPTION            1
#define configENABLE_FPU                1
#define configUSE_TIME_SLICING          1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configMAX_PRIORITIES            8
#define configMINIMAL_STACK_SIZE        256
#define configTOTAL_HEAP_SIZE           (96 * 1024)
#define configMAX_TASK_NAME_LEN         16
#define configUSE_16_BIT_TICKS          0
#define configIDLE_SHOULD_YIELD         1
#define configUSE_MUTEXES               0
#define configUSE_TIMERS                0
#define configSUPPORT_DYNAMIC_ALLOCATION 1
#define configSUPPORT_STATIC_ALLOCATION  0
#define configUSE_IDLE_HOOK             0
#define configUSE_MALLOC_FAILED_HOOK    1
#define configUSE_TICK_HOOK             0

/* Diagnostics are on in this project on purpose: the whole point is to
 * catch stack and API misuse in simulation before it costs a flight. */
#define configCHECK_FOR_STACK_OVERFLOW  2
#define configASSERT(x)                 do { if ((x) == 0) vAssertCalled(__FILE__, __LINE__); } while (0)

#define configPRIO_BITS                 4
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY   15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5
#define configKERNEL_INTERRUPT_PRIORITY \
    (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY \
    (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

#define INCLUDE_vTaskDelay              1
#define INCLUDE_vTaskDelayUntil         1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_xTaskGetSchedulerState  1

void vAssertCalled(const char *file, int line);

#endif
