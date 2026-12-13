#ifndef QUEUE_H
#define QUEUE_H

#include "FreeRTOS.h"

typedef struct sim_queue *QueueHandle_t;

/* Static allocation only: the queue and its storage come from a fixed arena. */
QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t item_size);
BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait_ticks);
BaseType_t xQueueReceive(QueueHandle_t queue, void *out, TickType_t wait_ticks);
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t queue);
uint32_t uxQueueSendCount(QueueHandle_t queue);
uint32_t uxQueueTimeoutCount(QueueHandle_t queue);

#endif /* QUEUE_H */
