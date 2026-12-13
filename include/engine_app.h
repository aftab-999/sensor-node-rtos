/* The engine node: the four firmware tasks of one ECU on the vehicle network,
 * publishing ENGINE_STATUS on the same DBC message the CAN project uses. */
#ifndef ENGINE_APP_H
#define ENGINE_APP_H

#include "FreeRTOS.h"
#include "can_periph.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#define ENGINE_SAMPLE_PERIOD_MS 10u
#define ENGINE_PUBLISH_PERIOD_MS 20u
#define ENGINE_DIAG_PERIOD_MS 50u
#define ENGINE_HEALTH_PERIOD_MS 10u

#define ENGINE_PUBLISH_DEADLINE_MS 50u
#define ENGINE_DIAG_DEADLINE_MS 100u
#define ENGINE_WATCHDOG_TIMEOUT_MS 100u

#define ENGINE_TASK_PRIO_PUBLISH 4u
#define ENGINE_TASK_PRIO_SAMPLE 3u
#define ENGINE_TASK_PRIO_DIAG 2u
#define ENGINE_TASK_PRIO_HEALTH 1u
#define ENGINE_TASK_PRIO_TESTER 1u

#define ENGINE_FILTER_WORK_TICKS 3u
#define ENGINE_MEASURE_FILTER_TICKS 12u

typedef enum {
    ENGINE_LOCK_MUTEX = 0,
    ENGINE_LOCK_BINARY_SEMAPHORE = 1
} engine_lock_kind_t;

typedef enum {
    ENGINE_MODE_DRIVE = 0,      /* normal running, tester on the bus */
    ENGINE_MODE_INVERSION,      /* the lock-contention measurement */
    ENGINE_MODE_STALL,          /* a task hogs the core: the watchdog must reset */
    ENGINE_MODE_LOCK_HOG        /* the lock is held too long: publish misses its deadline */
} engine_mode_t;

typedef struct {
    uint32_t request_id;
    TickType_t requested_tick;
} diag_request_t;

typedef struct {
    uint32_t request_id;
    float engine_speed_rpm;
    TickType_t served_tick;
} diag_response_t;

typedef struct {
    engine_mode_t mode;
    engine_lock_kind_t lock_kind;

    can_periph_t can;
    SemaphoreHandle_t can_lock;
    QueueHandle_t sample_queue;      /* sample task -> publish task */
    QueueHandle_t diag_request_queue; /* tester -> diag task */
    QueueHandle_t diag_response_queue;/* diag task -> tester */

    float engine_speed_rpm;
    float coolant_temp_c;
    float throttle_pct;
    float last_sampled_rpm;

    uint32_t samples_taken;
    uint32_t frames_published;
    uint32_t diag_requests;
    uint32_t diag_responses;
    uint32_t deadline_misses;
    uint32_t lock_timeouts;
    TickType_t diag_latency_worst;

    TickType_t last_publish_tick;
    TickType_t max_publish_interval;
    TickType_t publish_deadline_worst;
    TickType_t stop_tick;

    /* measurement of the publish task blocked on the lock */
    TickType_t block_start_tick;
    TickType_t block_ticks;
    int block_measured;
    UBaseType_t diag_priority_peak;
    TickType_t diag_hold_start;
    TickType_t diag_hold_ticks;

    TaskHandle_t publish_task;
    TaskHandle_t sample_task;
    TaskHandle_t diag_task;
    TaskHandle_t health_task;
} engine_node_t;

void engine_app_init(engine_node_t *node, engine_mode_t mode, engine_lock_kind_t lock);
void engine_app_start(engine_node_t *node); /* creates the tasks and runs the model */

#endif /* ENGINE_APP_H */
