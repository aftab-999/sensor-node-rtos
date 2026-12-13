/* The engine node firmware: four tasks on the FreeRTOS-shaped API.
 *
 *   sample   (prio 3, 10 ms)  reads the engine signals, filters them, and hands
 *                             the value to the publish task through a queue.
 *   publish  (prio 4, 20 ms)  builds ENGINE_STATUS from the DBC codec and sends
 *                             it, holding the shared CAN lock for the send.
 *   diag     (prio 2, 50 ms)  answers diagnostic requests, and runs the CAN
 *                             controller self-test while holding the same lock.
 *   health   (prio 1, 10 ms)  checks every deadline and kicks the watchdog.
 *
 * A tester task belongs to the model, not to the node: it stands in for the
 * diagnostic tool on the other end of the bus.
 */
#include <string.h>

#include "dbc_codecs.h"
#include "engine_app.h"
#include "sim_sched.h"
#include "task.h"

static void delay_until(TickType_t *next, TickType_t period)
{
    TickType_t now = xTaskGetTickCount();
    TickType_t target = *next + period;
    if ((int32_t)(target - now) > 0) {
        vTaskDelay(target - now);
    } else if ((TickType_t)(now - target) > period) {
        *next = now; /* fell behind by more than a period: resync */
        return;
    }
    *next = target;
}

static void watch_priority(void *ctx)
{
    engine_node_t *node = ctx;
    UBaseType_t priority = uxTaskPriorityGet(xTaskGetCurrentTaskHandle());
    if (priority > node->diag_priority_peak) {
        node->diag_priority_peak = priority;
    }
}

/* ------------------------------------------------------------------ sample */

static void sample_task(void *arg)
{
    engine_node_t *node = arg;
    TickType_t next = xTaskGetTickCount();
    TickType_t start = next;
    uint32_t work = (node->mode == ENGINE_MODE_INVERSION)
                        ? ENGINE_MEASURE_FILTER_TICKS
                        : ENGINE_FILTER_WORK_TICKS;

    for (;;) {
        TickType_t now = xTaskGetTickCount();

        if (node->mode == ENGINE_MODE_INVERSION) {
            /* One filter run, placed where it pre-empts the lock holder. */
            TickType_t target = start + 105u;
            if ((int32_t)(target - now) > 0) {
                vTaskDelay(target - now);
            }
            vTaskWork(work);
            vTaskDelay(1000u);
            continue;
        }

        if (node->mode == ENGINE_MODE_STALL && (TickType_t)(now - start) >= 200u &&
            (TickType_t)(now - start) < 200u + 400u) {
            /* A task that never yields: the health task cannot run, so only an
             * independent watchdog can save the node. */
            vTaskWork(400u);
        }

        node->engine_speed_rpm = 2000.0f + (float)((now / 10u) % 40u) * 25.0f;
        node->coolant_temp_c = 85.0f;
        node->throttle_pct = 20.0f + (float)((now / 20u) % 10u);
        node->samples_taken++;

        vTaskWork(work);

        node->last_sampled_rpm = node->engine_speed_rpm;
        (void)xQueueSend(node->sample_queue, &node->last_sampled_rpm,
                         pdMS_TO_TICKS(5));

        delay_until(&next, pdMS_TO_TICKS(ENGINE_SAMPLE_PERIOD_MS));
    }
}

/* ----------------------------------------------------------------- publish */

static void publish_task(void *arg)
{
    engine_node_t *node = arg;
    TickType_t next = xTaskGetTickCount();
    TickType_t start = next;

    for (;;) {
        if (node->mode == ENGINE_MODE_INVERSION) {
            TickType_t target = start + 102u;
            TickType_t now = xTaskGetTickCount();
            if ((int32_t)(target - now) > 0) {
                vTaskDelay(target - now);
            }
        } else {
            delay_until(&next, pdMS_TO_TICKS(ENGINE_PUBLISH_PERIOD_MS));
        }

        /* Drain whatever the sample task queued and publish the newest value:
         * the queue carries "latest sample", not a backlog. */
        float rpm = node->last_sampled_rpm;
        if (node->mode != ENGINE_MODE_INVERSION) {
            float queued;
            while (xQueueReceive(node->sample_queue, &queued, 0u) == pdTRUE) {
                rpm = queued;
            }
        }

        engine_status_t status;
        status.engine_speed = rpm;
        status.coolant_temp = node->coolant_temp_c;
        status.throttle_pos = node->throttle_pct;

        uint8_t data[8];
        uint8_t dlc = dbc_engine_status_pack(data, &status);

        can_frame_t frame;
        memset(&frame, 0, sizeof(frame));
        frame.id = DBC_ENGINE_STATUS_ID;
        frame.dlc = dlc;
        memcpy(frame.data, data, dlc);

        TickType_t asked = xTaskGetTickCount();
        BaseType_t taken = xSemaphoreTake(node->can_lock,
                                          pdMS_TO_TICKS(ENGINE_PUBLISH_DEADLINE_MS));
        TickType_t waited = xTaskGetTickCount() - asked;

        if (taken == pdTRUE) {
            if (node->mode == ENGINE_MODE_INVERSION && !node->block_measured) {
                node->block_start_tick = asked;
                node->block_ticks = waited;
                node->block_measured = 1;
            }
            if (waited > node->publish_deadline_worst) {
                node->publish_deadline_worst = waited;
            }
            (void)can_periph_send(&node->can, &frame);
            (void)xSemaphoreGive(node->can_lock);
            node->frames_published++;

            TickType_t now = xTaskGetTickCount();
            if (node->last_publish_tick != 0u) {
                TickType_t interval = now - node->last_publish_tick;
                if (interval > node->max_publish_interval) {
                    node->max_publish_interval = interval;
                }
            }
            node->last_publish_tick = now;
        } else {
            node->deadline_misses++;
            node->lock_timeouts++;
        }

        if (node->mode == ENGINE_MODE_INVERSION) {
            vTaskDelay(1000u);
        }
    }
}

/* -------------------------------------------------------------------- diag */

static void diag_task(void *arg)
{
    engine_node_t *node = arg;
    TickType_t next = xTaskGetTickCount();
    TickType_t start = next;

    for (;;) {
        if (node->mode == ENGINE_MODE_INVERSION) {
            TickType_t now = xTaskGetTickCount();
            TickType_t target = start + 100u;
            if ((int32_t)(target - now) > 0) {
                vTaskDelay(target - now);
            }
            node->diag_hold_start = xTaskGetTickCount();
            if (xSemaphoreTake(node->can_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
                can_periph_self_test(&node->can, watch_priority, node);
                (void)xSemaphoreGive(node->can_lock);
            }
            node->diag_hold_ticks = xTaskGetTickCount() - node->diag_hold_start;
            vTaskDelay(1000u);
            continue;
        }

        delay_until(&next, pdMS_TO_TICKS(ENGINE_DIAG_PERIOD_MS));

        if (node->mode == ENGINE_MODE_LOCK_HOG &&
            (TickType_t)(xTaskGetTickCount() - start) >= 100u &&
            (TickType_t)(xTaskGetTickCount() - start) < 400u) {
            /* The controller is held far longer than the publish deadline. */
            if (xSemaphoreTake(node->can_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
                can_periph_self_test(&node->can, NULL, NULL);
                /* A controller stuck in reconfiguration: the lock is held for
                 * far longer than the publish deadline. */
                vTaskDelay(200u);
                (void)xSemaphoreGive(node->can_lock);
            }
            continue;
        }

        diag_request_t request;
        if (xQueueReceive(node->diag_request_queue, &request, 0u) == pdTRUE) {
            node->diag_requests++;
            diag_response_t response;
            response.request_id = request.request_id;
            response.engine_speed_rpm = node->last_sampled_rpm;

            if (xSemaphoreTake(node->can_lock, pdMS_TO_TICKS(ENGINE_DIAG_DEADLINE_MS)) == pdTRUE) {
                can_frame_t frame;
                memset(&frame, 0, sizeof(frame));
                frame.id = DBC_DASHBOARD_STATUS_ID; /* response channel */
                frame.dlc = 4;
                memcpy(frame.data, &response.request_id, 4);
                (void)can_periph_send(&node->can, &frame);
                (void)xSemaphoreGive(node->can_lock);
                response.served_tick = xTaskGetTickCount();
                TickType_t latency = response.served_tick - request.requested_tick;
                if (latency > node->diag_latency_worst) {
                    node->diag_latency_worst = latency;
                }
                (void)xQueueSend(node->diag_response_queue, &response, 0u);
                node->diag_responses++;
            } else {
                node->deadline_misses++;
            }
        }
    }
}

/* ------------------------------------------------------------------ health */

static void health_task(void *arg)
{
    engine_node_t *node = arg;
    TickType_t next = xTaskGetTickCount();

    for (;;) {
        delay_until(&next, pdMS_TO_TICKS(ENGINE_HEALTH_PERIOD_MS));

        TickType_t now = xTaskGetTickCount();

        if (node->stop_tick != 0u && now >= node->stop_tick) {
            vTaskStopScheduler();
            return;
        }

        if (node->last_publish_tick != 0u &&
            (TickType_t)(now - node->last_publish_tick) >
                pdMS_TO_TICKS(ENGINE_PUBLISH_DEADLINE_MS)) {
            node->deadline_misses++;
            vTaskStopScheduler();
            return;
        }

        sim_watchdog_kick();
    }
}

/* ------------------------------------------------------------------ tester */

static void tester_task(void *arg)
{
    engine_node_t *node = arg;
    TickType_t next = xTaskGetTickCount();
    uint32_t request_id = 1u;

    for (;;) {
        delay_until(&next, pdMS_TO_TICKS(100u));

        diag_request_t request;
        request.request_id = request_id++;
        request.requested_tick = xTaskGetTickCount();
        (void)xQueueSend(node->diag_request_queue, &request, 0u);

        diag_response_t response;
        (void)xQueueReceive(node->diag_response_queue, &response, 0u);
    }
}

/* --------------------------------------------------------------------- app */

void engine_app_init(engine_node_t *node, engine_mode_t mode, engine_lock_kind_t lock)
{
    memset(node, 0, sizeof(*node));
    node->mode = mode;
    node->lock_kind = lock;
    can_periph_init(&node->can);

    node->can_lock = (lock == ENGINE_LOCK_MUTEX) ? xSemaphoreCreateMutex()
                                                 : xSemaphoreCreateBinary();
    if (lock == ENGINE_LOCK_BINARY_SEMAPHORE) {
        (void)xSemaphoreGive(node->can_lock); /* binary starts available */
    }
    node->sample_queue = xQueueCreate(4u, sizeof(float));
    node->diag_request_queue = xQueueCreate(4u, sizeof(diag_request_t));
    node->diag_response_queue = xQueueCreate(4u, sizeof(diag_response_t));

    node->engine_speed_rpm = 2000.0f;
    node->coolant_temp_c = 85.0f;
    node->throttle_pct = 20.0f;
    node->last_sampled_rpm = 2000.0f;
    node->stop_tick = 1000u;
    if (mode == ENGINE_MODE_INVERSION) {
        node->stop_tick = 200u;
    }
}

void engine_app_start(engine_node_t *node)
{
    (void)xTaskCreate(publish_task, "publish", 4096u, node,
                      ENGINE_TASK_PRIO_PUBLISH, &node->publish_task);
    (void)xTaskCreate(sample_task, "sample", 4096u, node,
                      ENGINE_TASK_PRIO_SAMPLE, &node->sample_task);
    (void)xTaskCreate(diag_task, "diag", 4096u, node,
                      ENGINE_TASK_PRIO_DIAG, &node->diag_task);
    (void)xTaskCreate(health_task, "health", 4096u, node,
                      ENGINE_TASK_PRIO_HEALTH, &node->health_task);
    if (node->mode != ENGINE_MODE_INVERSION) {
        (void)xTaskCreate(tester_task, "tester", 4096u, node,
                          ENGINE_TASK_PRIO_TESTER, NULL);
    }

    sim_watchdog_enable(pdMS_TO_TICKS(ENGINE_WATCHDOG_TIMEOUT_MS));
    vTaskStartScheduler();
}
