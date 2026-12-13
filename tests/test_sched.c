#include <string.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "sim_sched.h"
#include "task.h"
#include "test.h"

/* --- queue ordering ------------------------------------------------------ */

static QueueHandle_t order_queue;
static int order_received[3];

static void order_sender(void *arg)
{
    (void)arg;
    for (int i = 1; i <= 3; i++) {
        (void)xQueueSend(order_queue, &i, 0u);
    }
    vTaskDelay(1000u);
}

static void order_receiver(void *arg)
{
    (void)arg;
    for (int i = 0; i < 3; i++) {
        (void)xQueueReceive(order_queue, &order_received[i], 100u);
    }
    vTaskDelay(1000u);
}

/* --- blocking receive with a timeout ------------------------------------- */

static QueueHandle_t block_queue;
static int block_got;
static TickType_t block_woke_at;
static int block_timeout_result;

static void block_sender(void *arg)
{
    (void)arg;
    vTaskDelay(5u);
    int value = 42;
    (void)xQueueSend(block_queue, &value, 0u);
    vTaskDelay(1000u);
}

static void block_receiver(void *arg)
{
    (void)arg;
    block_timeout_result = xQueueReceive(block_queue, &block_got, 3u);
    block_timeout_result = (block_timeout_result == pdTRUE) ? 1 : 0;
    int value = 0;
    if (xQueueReceive(block_queue, &value, 100u) == pdTRUE) {
        block_got = value;
        block_woke_at = xTaskGetTickCount();
    }
    vTaskDelay(1000u);
}

/* --- mutual exclusion and priority inheritance --------------------------- */

static SemaphoreHandle_t shared_lock;
static volatile int inside;
static volatile int overlap_seen;
static UBaseType_t holder_priority_during_hold;
static TickType_t low_hold_start;

static void low_task(void *arg)
{
    (void)arg;
    (void)xSemaphoreTake(shared_lock, portMAX_DELAY);
    low_hold_start = xTaskGetTickCount();
    inside = 1;
    for (int i = 0; i < 10; i++) {
        vTaskWork(1u);
        holder_priority_during_hold = uxTaskPriorityGet(xTaskGetCurrentTaskHandle());
    }
    inside = 0;
    (void)xSemaphoreGive(shared_lock);
    vTaskDelay(1000u);
}

static void high_task(void *arg)
{
    (void)arg;
    vTaskDelay(2u); /* let the low-priority task take the lock first */
    (void)xSemaphoreTake(shared_lock, portMAX_DELAY);
    if (inside) {
        overlap_seen = 1;
    }
    (void)xSemaphoreGive(shared_lock);
    vTaskDelay(1000u);
}

static void medium_task(void *arg)
{
    (void)arg;
    vTaskDelay(4u);
    vTaskWork(20u); /* CPU work that never touches the lock */
    vTaskDelay(1000u);
}

/* --- pre-emption --------------------------------------------------------- */

static char run_order[8];
static int run_index;

static void prio_high(void *arg)
{
    (void)arg;
    vTaskDelay(3u);
    run_order[run_index++] = 'H';
    vTaskDelay(1000u);
}

static void prio_low(void *arg)
{
    (void)arg;
    run_order[run_index++] = 'L';
    vTaskWork(10u);
    run_order[run_index++] = 'l';
    vTaskDelay(1000u);
}

/* --- watchdog ------------------------------------------------------------ */

static void hog_task(void *arg)
{
    (void)arg;
    vTaskWork(200u); /* never kicks the watchdog */
    vTaskDelay(1000u);
}

void test_sched(void)
{
    /* FIFO order through a queue. */
    sim_sched_reset();
    order_queue = xQueueCreate(4u, sizeof(int));
    CHECK(order_queue != NULL);
    (void)xTaskCreate(order_sender, "sender", 2048u, NULL, 2u, NULL);
    (void)xTaskCreate(order_receiver, "receiver", 2048u, NULL, 3u, NULL);
    vTaskStartScheduler();
    CHECK_INT(order_received[0], 1);
    CHECK_INT(order_received[1], 2);
    CHECK_INT(order_received[2], 3);
    CHECK_INT(uxQueueSendCount(order_queue), 3);

    /* A blocking receive returns as soon as the item arrives. */
    sim_sched_reset();
    block_queue = xQueueCreate(2u, sizeof(int));
    block_got = 0;
    block_timeout_result = -1;
    block_woke_at = 0;
    (void)xTaskCreate(block_sender, "sender", 2048u, NULL, 2u, NULL);
    (void)xTaskCreate(block_receiver, "receiver", 2048u, NULL, 3u, NULL);
    vTaskStartScheduler();
    CHECK_INT(block_timeout_result, 0); /* the first receive timed out */
    CHECK_INT(block_got, 42);
    CHECK_INT(block_woke_at, 5); /* woken by the item, not by the timeout */
    CHECK_INT(uxQueueTimeoutCount(block_queue), 1);

    /* A mutex keeps the section to one task and lifts the holder's priority
     * to the priority of the task waiting for it. */
    sim_sched_reset();
    shared_lock = xSemaphoreCreateMutex();
    CHECK(shared_lock != NULL);
    inside = 0;
    overlap_seen = 0;
    holder_priority_during_hold = 0;
    low_hold_start = 0;
    (void)xTaskCreate(low_task, "low", 2048u, NULL, 1u, NULL);
    (void)xTaskCreate(medium_task, "medium", 2048u, NULL, 3u, NULL);
    (void)xTaskCreate(high_task, "high", 2048u, NULL, 4u, NULL);
    vTaskStartScheduler();
    CHECK_INT(overlap_seen, 0);
    CHECK_INT(holder_priority_during_hold, 4); /* inherited from the waiter */

    /* The same scenario with a binary semaphore: no inheritance, so the
     * holder keeps its own priority. */
    sim_sched_reset();
    shared_lock = xSemaphoreCreateBinary();
    (void)xSemaphoreGive(shared_lock);
    inside = 0;
    overlap_seen = 0;
    holder_priority_during_hold = 0;
    (void)xTaskCreate(low_task, "low", 2048u, NULL, 1u, NULL);
    (void)xTaskCreate(medium_task, "medium", 2048u, NULL, 3u, NULL);
    (void)xTaskCreate(high_task, "high", 2048u, NULL, 4u, NULL);
    vTaskStartScheduler();
    CHECK_INT(overlap_seen, 0);
    CHECK_INT(holder_priority_during_hold, 1); /* nothing inherited */

    /* A higher-priority task pre-empts a running lower-priority one. */
    sim_sched_reset();
    run_index = 0;
    memset(run_order, 0, sizeof(run_order));
    (void)xTaskCreate(prio_low, "low", 2048u, NULL, 1u, NULL);
    (void)xTaskCreate(prio_high, "high", 2048u, NULL, 4u, NULL);
    vTaskStartScheduler();
    CHECK_INT(run_order[0], 'L');
    CHECK_INT(run_order[1], 'H');
    CHECK_INT(run_order[2], 'l');
    CHECK(sim_preemptions() >= 1u);

    /* The independent watchdog trips when nobody kicks it. */
    sim_sched_reset();
    sim_watchdog_enable(20u);
    (void)xTaskCreate(hog_task, "hog", 2048u, NULL, 2u, NULL);
    vTaskStartScheduler();
    CHECK_INT(sim_watchdog_trips(), 1);
    CHECK_INT(sim_stop_reason(), SIM_STOP_WATCHDOG);
}
