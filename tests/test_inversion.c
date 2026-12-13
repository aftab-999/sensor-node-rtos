#include "engine_app.h"
#include "sim_sched.h"
#include "test.h"

/* The measurement: a low-priority task holds the shared CAN lock for a
 * controller self-test while the high-priority publish task needs it, and a
 * medium-priority task with real CPU work sits between them. With a mutex the
 * holder inherits the waiter's priority and the medium task cannot push in.
 * With a binary semaphore it can, and the publish task waits much longer. */
void test_inversion(void)
{
    engine_node_t mutex_run;
    engine_node_t sem_run;

    sim_sched_reset();
    engine_app_init(&mutex_run, ENGINE_MODE_INVERSION, ENGINE_LOCK_MUTEX);
    engine_app_start(&mutex_run);

    sim_sched_reset();
    engine_app_init(&sem_run, ENGINE_MODE_INVERSION, ENGINE_LOCK_BINARY_SEMAPHORE);
    engine_app_start(&sem_run);

    /* Both runs measured the publish task blocked on the lock. */
    CHECK_INT(mutex_run.block_measured, 1);
    CHECK_INT(sem_run.block_measured, 1);

    /* The publish task asked for the lock at the same tick in both runs. */
    CHECK_INT(mutex_run.block_start_tick, sem_run.block_start_tick);

    /* Inheritance is visible: the diag task ran at the publisher's priority. */
    CHECK_INT(mutex_run.diag_priority_peak, ENGINE_TASK_PRIO_PUBLISH);
    CHECK_INT(sem_run.diag_priority_peak, ENGINE_TASK_PRIO_DIAG);

    /* The mutex run clears the self-test in 15 ticks; the semaphore run is
     * pushed behind 12 ticks of medium-priority work. */
    CHECK_INT(mutex_run.diag_hold_ticks, 15);
    CHECK_INT(sem_run.diag_hold_ticks, 27);

    /* So the publish task waits for the self-test alone with a mutex, and for
     * the self-test plus the medium-priority work with a binary semaphore. */
    CHECK_INT(mutex_run.block_ticks, 13);
    CHECK_INT(sem_run.block_ticks, 25);
    CHECK_INT(sem_run.block_ticks > mutex_run.block_ticks, 1);
    CHECK_INT(sem_run.block_ticks - mutex_run.block_ticks, 12);
}
