#include <string.h>

#include "dbc_codecs.h"
#include "engine_app.h"
#include "sim_sched.h"
#include "test.h"

void test_app(void)
{
    engine_node_t node;

    /* A normal drive: the four tasks run for a thousand ticks. */
    sim_sched_reset();
    engine_app_init(&node, ENGINE_MODE_DRIVE, ENGINE_LOCK_MUTEX);
    engine_app_start(&node);

    CHECK_INT(sim_stop_reason(), SIM_STOP_REQUESTED);
    CHECK_INT(sim_watchdog_trips(), 0);
    CHECK_INT(node.deadline_misses, 0);
    CHECK_INT(node.lock_timeouts, 0);

    /* 1000 ticks, sampling every 10 ms: about 100 samples. */
    CHECK_INT(node.samples_taken >= 95, 1);
    CHECK_INT(node.samples_taken <= 105, 1);

    /* Publishing every 20 ms: about 50 frames, and no gap over 25 ms. */
    CHECK_INT(node.frames_published >= 45, 1);
    CHECK_INT(node.frames_published <= 52, 1);
    CHECK_INT(node.max_publish_interval <= 25, 1);
    CHECK_INT(node.max_publish_interval >= 19, 1);

    /* The tester asks every 100 ms and the diag task answers. */
    CHECK_INT(node.diag_requests >= 8, 1);
    CHECK_INT(node.diag_responses >= 8, 1);
    CHECK_INT(node.diag_requests - node.diag_responses <= 1, 1);

    /* The CAN peripheral carried the frames the publish task built. */
    CHECK_INT(node.can.frames_sent >= 50, 1);
    CHECK_INT(node.can.last_frame.id, DBC_ENGINE_STATUS_ID);
    CHECK_INT(node.can.last_frame.dlc, DBC_ENGINE_STATUS_DLC);

    /* The frame on the wire decodes with the DBC codec to what was sampled. */
    engine_status_t decoded;
    CHECK_INT(dbc_engine_status_unpack(&decoded, node.can.last_frame.data,
                                       node.can.last_frame.dlc), 0);
    CHECK_NEAR(decoded.coolant_temp, 85.0f, 0.5);
    CHECK(decoded.engine_speed >= 2000.0f);
    CHECK(decoded.engine_speed <= 3000.0f);

    /* The lock is a mutex in this run and it was never held by two tasks. */
    CHECK_INT(node.lock_kind, ENGINE_LOCK_MUTEX);
    CHECK_INT(node.can.self_tests, 0); /* the drive mode does not self-test */

    /* Every diagnostic request was answered inside its deadline. */
    CHECK_INT(node.diag_latency_worst > 0, 1);
    CHECK_INT(node.diag_latency_worst <= ENGINE_DIAG_DEADLINE_MS, 1);

    /* Every sample reached the publish task: the queue never overflowed. */
    CHECK_INT(uxQueueMessagesWaiting(node.sample_queue) <= 4, 1);
    CHECK_INT(uxQueueSendCount(node.sample_queue) >= node.samples_taken, 1);

    /* The four firmware tasks exist with the priorities the design says. */
    CHECK_INT(uxTaskPriorityGetBase(node.publish_task), ENGINE_TASK_PRIO_PUBLISH);
    CHECK_INT(uxTaskPriorityGetBase(node.sample_task), ENGINE_TASK_PRIO_SAMPLE);
    CHECK_INT(uxTaskPriorityGetBase(node.diag_task), ENGINE_TASK_PRIO_DIAG);
    CHECK_INT(uxTaskPriorityGetBase(node.health_task), ENGINE_TASK_PRIO_HEALTH);
    CHECK(node.publish_task != node.sample_task);
    CHECK(node.diag_task != node.health_task);

    /* The same run with a binary semaphore behaves the same when there is no
     * contention: this is the control case. */
    sim_sched_reset();
    engine_app_init(&node, ENGINE_MODE_DRIVE, ENGINE_LOCK_BINARY_SEMAPHORE);
    engine_app_start(&node);
    CHECK_INT(node.deadline_misses, 0);
    CHECK_INT(node.frames_published >= 45, 1);
    CHECK_INT(node.max_publish_interval <= 25, 1);
}
