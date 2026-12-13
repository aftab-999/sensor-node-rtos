#ifndef TASK_H
#define TASK_H

#include "FreeRTOS.h"

typedef struct sim_task *TaskHandle_t;
typedef void (*TaskFunction_t)(void *argument);

BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t stack_bytes,
                       void *argument, UBaseType_t priority, TaskHandle_t *created);

void vTaskDelay(TickType_t ticks);

/* Consume CPU for a number of ticks. One tick of work is one millisecond of
 * the modelled core; the scheduler may pre-empt between ticks, exactly where a
 * SysTick would. */
void vTaskWork(TickType_t ticks);

TickType_t xTaskGetTickCount(void);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
const char *pcTaskGetName(TaskHandle_t task);
UBaseType_t uxTaskPriorityGet(TaskHandle_t task);      /* effective priority */
UBaseType_t uxTaskPriorityGetBase(TaskHandle_t task);  /* priority without inheritance */

/* Runs the model until every task is blocked forever or a reset is requested. */
void vTaskStartScheduler(void);

/* The watchdog path: stop the model as a reset would stop the core. */
void vTaskStopScheduler(void);
int xTaskSchedulerRunning(void);

#endif /* TASK_H */
