/* Instrumentation for the host model: the tick, the independent watchdog, and
 * what the scheduler did. Tests read these; the firmware does not. */
#ifndef SIM_SCHED_H
#define SIM_SCHED_H

#include "FreeRTOS.h"

/* Discard every task, queue and semaphore. Used between scenarios. */
void sim_sched_reset(void);

/* The independent watchdog: the health task kicks it, and the model trips it
 * from the tick if it is not kicked in time, whatever the tasks are doing. */
void sim_watchdog_enable(TickType_t timeout_ticks);
void sim_watchdog_kick(void);
uint32_t sim_watchdog_trips(void);
int sim_watchdog_enabled(void);

/* Why the scheduler stopped. */
typedef enum {
    SIM_STOP_NONE = 0,
    SIM_STOP_DEADLOCK = 1,   /* every task blocked forever */
    SIM_STOP_WATCHDOG = 2,   /* independent watchdog tripped */
    SIM_STOP_REQUESTED = 3   /* a task asked for a reset */
} sim_stop_reason_t;

sim_stop_reason_t sim_stop_reason(void);
uint32_t sim_context_switches(void);
uint32_t sim_preemptions(void);

#endif /* SIM_SCHED_H */
