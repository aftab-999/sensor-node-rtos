/* A small FreeRTOS-shaped API for a deterministic host model.
 *
 * The engine node is written against the FreeRTOS API (tasks, queues, mutexes,
 * binary semaphores, ticks, priorities). This header and sim_sched.c implement
 * the subset the node uses, with a 1 ms tick, pre-emptive priority scheduling
 * and priority inheritance on mutexes, so the task code and the timing
 * behaviour can be exercised on a host with no board attached.
 *
 * It is a model, not the FreeRTOS kernel. It is not a port and it does not
 * pretend to reproduce every kernel detail.
 */
#ifndef FREERTOS_H
#define FREERTOS_H

#include <stddef.h>
#include <stdint.h>

typedef uint32_t TickType_t;
typedef int32_t BaseType_t;
typedef uint32_t UBaseType_t;
typedef uint16_t StackType_t;

#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define pdFAIL 0
#define portMAX_DELAY ((TickType_t)0xFFFFFFFFu)

#define configTICK_RATE_HZ 1000u
#define configMAX_PRIORITIES 6u
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define pdTICKS_TO_MS(ticks) ((uint32_t)(ticks))

#endif /* FREERTOS_H */
