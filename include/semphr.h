#ifndef SEMPHR_H
#define SEMPHR_H

#include "FreeRTOS.h"
#include "task.h"

typedef struct sim_sem *SemaphoreHandle_t;

/* A mutex carries priority inheritance: a task that blocks on it lends its
 * priority to the holder for as long as the holder keeps it. */
SemaphoreHandle_t xSemaphoreCreateMutex(void);

/* A binary semaphore carries no inheritance and no owner: it is the control
 * case for the inversion measurement. */
SemaphoreHandle_t xSemaphoreCreateBinary(void);

BaseType_t xSemaphoreTake(SemaphoreHandle_t sem, TickType_t wait_ticks);
BaseType_t xSemaphoreGive(SemaphoreHandle_t sem);
TaskHandle_t xSemaphoreGetHolder(SemaphoreHandle_t sem);

#endif /* SEMPHR_H */
