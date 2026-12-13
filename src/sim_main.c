/* Scenario runner: prints what the node does, so the behaviour can be read
 * without a debugger. Nothing here touches hardware. */
#include <stdio.h>
#include <string.h>

#include "engine_app.h"
#include "sim_sched.h"

static void run(engine_node_t *node, engine_mode_t mode, engine_lock_kind_t lock)
{
    sim_sched_reset();
    engine_app_init(node, mode, lock);
    engine_app_start(node);
}

static const char *stop_name(sim_stop_reason_t reason)
{
    switch (reason) {
    case SIM_STOP_NONE: return "still running";
    case SIM_STOP_DEADLOCK: return "all tasks blocked";
    case SIM_STOP_WATCHDOG: return "watchdog reset";
    case SIM_STOP_REQUESTED: return "stopped by a task";
    default: return "?";
    }
}

int main(void)
{
    engine_node_t node;

    printf("sensor-node-rtos: the engine node of the vehicle network\n");
    printf("FreeRTOS-shaped model, 1 ms tick, four firmware tasks\n\n");

    run(&node, ENGINE_MODE_DRIVE, ENGINE_LOCK_MUTEX);
    printf("normal drive, 1000 ticks\n");
    printf("  samples taken      : %u\n", (unsigned)node.samples_taken);
    printf("  frames published   : %u\n", (unsigned)node.frames_published);
    printf("  worst publish gap  : %u ms\n", (unsigned)node.max_publish_interval);
    printf("  diag requests      : %u, answered %u\n",
           (unsigned)node.diag_requests, (unsigned)node.diag_responses);
    printf("  deadline misses    : %u\n", (unsigned)node.deadline_misses);
    printf("  CAN self-tests     : %u\n", (unsigned)node.can.self_tests);
    printf("  stop reason        : %s\n\n", stop_name(sim_stop_reason()));

    run(&node, ENGINE_MODE_INVERSION, ENGINE_LOCK_MUTEX);
    printf("priority inversion, mutex with inheritance\n");
    printf("  publish blocked for: %u ms (asked at tick %u)\n",
           (unsigned)node.block_ticks, (unsigned)node.block_start_tick);
    printf("  diag priority peak : %u (base %u)\n",
           (unsigned)node.diag_priority_peak, (unsigned)ENGINE_TASK_PRIO_DIAG);
    printf("  diag held the lock : %u ms\n\n", (unsigned)node.diag_hold_ticks);

    run(&node, ENGINE_MODE_INVERSION, ENGINE_LOCK_BINARY_SEMAPHORE);
    printf("priority inversion, binary semaphore with no inheritance\n");
    printf("  publish blocked for: %u ms (asked at tick %u)\n",
           (unsigned)node.block_ticks, (unsigned)node.block_start_tick);
    printf("  diag priority peak : %u (base %u)\n",
           (unsigned)node.diag_priority_peak, (unsigned)ENGINE_TASK_PRIO_DIAG);
    printf("  diag held the lock : %u ms\n\n", (unsigned)node.diag_hold_ticks);

    run(&node, ENGINE_MODE_STALL, ENGINE_LOCK_MUTEX);
    printf("a task hogs the core\n");
    printf("  watchdog trips     : %u\n", (unsigned)sim_watchdog_trips());
    printf("  stop reason        : %s\n\n", stop_name(sim_stop_reason()));

    run(&node, ENGINE_MODE_LOCK_HOG, ENGINE_LOCK_MUTEX);
    printf("the CAN lock is held for 215 ms\n");
    printf("  frames published   : %u\n", (unsigned)node.frames_published);
    printf("  deadline misses    : %u\n", (unsigned)node.deadline_misses);
    printf("  stop reason        : %s\n", stop_name(sim_stop_reason()));

    return 0;
}
