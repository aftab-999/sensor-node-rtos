#include "engine_app.h"
#include "sim_sched.h"
#include "test.h"

void test_watchdog(void)
{
    engine_node_t node;

    /* A task that never yields starves the health task, so only the
     * independent watchdog can reset the node. */
    sim_sched_reset();
    engine_app_init(&node, ENGINE_MODE_STALL, ENGINE_LOCK_MUTEX);
    engine_app_start(&node);
    CHECK_INT(sim_stop_reason(), SIM_STOP_WATCHDOG);
    CHECK_INT(sim_watchdog_trips(), 1);

    /* The CAN lock held far longer than the publish deadline: no frame goes
     * out, the health task sees the deadline go by and resets the node. The
     * health task is the lower-priority task here, so this only works because
     * the stuck controller is waiting, not spinning. */
    sim_sched_reset();
    engine_app_init(&node, ENGINE_MODE_LOCK_HOG, ENGINE_LOCK_MUTEX);
    engine_app_start(&node);
    CHECK_INT(node.deadline_misses >= 1, 1);
    CHECK_INT(node.frames_published <= 10, 1);
    CHECK_INT(sim_stop_reason(), SIM_STOP_REQUESTED);
    CHECK_INT(sim_watchdog_trips(), 0); /* the health task got there first */
}
