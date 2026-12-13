/* The host model behind the FreeRTOS-shaped API.
 *
 * One millisecond tick, pre-emptive priority scheduling, tasks on their own
 * ucontext stacks, queues with blocking send and receive, mutexes with priority
 * inheritance and binary semaphores without it, and an independent watchdog
 * that trips from the tick. Static storage throughout: no malloc.
 */
#define _XOPEN_SOURCE 700

#include <string.h>
#include <ucontext.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "sim_sched.h"
#include "task.h"

#define SIM_MAX_TASKS 8
#define SIM_MAX_WAITERS 8
#define SIM_MAX_HELD 4
#define SIM_STACK_BYTES (128u * 1024u)
#define SIM_MAX_QUEUES 8
#define SIM_MAX_SEMS 8
#define SIM_ARENA_BYTES 8192u

typedef enum {
    TASK_FREE = 0,
    TASK_READY,
    TASK_RUNNING,
    TASK_BLOCKED,
    TASK_DONE
} sim_state_t;

struct sim_sem;

struct sim_task {
    ucontext_t ctx;
    TaskFunction_t fn;
    void *arg;
    const char *name;
    UBaseType_t base_priority;
    UBaseType_t priority;
    sim_state_t state;
    TickType_t wake_tick;
    struct sim_sem *held[SIM_MAX_HELD];
    int held_count;
    int started;
    uint32_t switches;
    char *stack;
};

struct sim_queue {
    uint8_t *storage;
    UBaseType_t length;
    UBaseType_t item_size;
    UBaseType_t head;
    UBaseType_t tail;
    UBaseType_t count;
    struct sim_task *recv_waiters[SIM_MAX_WAITERS];
    int recv_waiters_count;
    struct sim_task *send_waiters[SIM_MAX_WAITERS];
    int send_waiters_count;
    uint32_t sends;
    uint32_t receives;
    uint32_t timeouts;
    int used;
};

struct sim_sem {
    int count;
    int is_mutex;
    struct sim_task *holder;
    struct sim_task *waiters[SIM_MAX_WAITERS];
    int waiter_count;
    uint32_t takes;
    uint32_t gives;
    uint32_t timeouts;
    int used;
};

static struct sim_task g_tasks[SIM_MAX_TASKS];
static char g_stacks[SIM_MAX_TASKS][SIM_STACK_BYTES];
static int g_task_count;
static struct sim_queue g_queues[SIM_MAX_QUEUES];
static struct sim_sem g_sems[SIM_MAX_SEMS];
static uint8_t g_arena[SIM_ARENA_BYTES];
static size_t g_arena_used;

static ucontext_t g_sched_ctx;
static struct sim_task *g_current;
static struct sim_task *g_starting;
static TickType_t g_tick;
static int g_running;
static uint32_t g_switches;
static uint32_t g_preemptions;
static sim_stop_reason_t g_stop_reason;

static int g_wd_enabled;
static TickType_t g_wd_timeout;
static TickType_t g_wd_last_kick;
static uint32_t g_wd_trips;

static void sim_task_entry(void);

void sim_sched_reset(void)
{
    memset(g_tasks, 0, sizeof(g_tasks));
    memset(g_queues, 0, sizeof(g_queues));
    memset(g_sems, 0, sizeof(g_sems));
    memset(g_arena, 0, sizeof(g_arena));
    g_arena_used = 0u;
    g_task_count = 0;
    g_current = NULL;
    g_starting = NULL;
    g_tick = 0u;
    g_running = 0;
    g_switches = 0u;
    g_preemptions = 0u;
    g_stop_reason = SIM_STOP_NONE;
    g_wd_enabled = 0;
    g_wd_timeout = 0u;
    g_wd_last_kick = 0u;
    g_wd_trips = 0u;
}

void sim_watchdog_enable(TickType_t timeout_ticks)
{
    g_wd_enabled = 1;
    g_wd_timeout = timeout_ticks;
    g_wd_last_kick = g_tick;
}

void sim_watchdog_kick(void)
{
    g_wd_last_kick = g_tick;
}

uint32_t sim_watchdog_trips(void)
{
    return g_wd_trips;
}

int sim_watchdog_enabled(void)
{
    return g_wd_enabled;
}

sim_stop_reason_t sim_stop_reason(void)
{
    return g_stop_reason;
}

uint32_t sim_context_switches(void)
{
    return g_switches;
}

uint32_t sim_preemptions(void)
{
    return g_preemptions;
}

/* ---------------------------------------------------------------- helpers */

static void wake(struct sim_task *task)
{
    if (task != NULL && task->state == TASK_BLOCKED) {
        task->state = TASK_READY;
    }
}

static struct sim_task *pick_next(void)
{
    struct sim_task *best = NULL;
    for (int i = 0; i < g_task_count; i++) {
        struct sim_task *task = &g_tasks[i];
        if (task->state != TASK_READY) {
            continue;
        }
        if (best == NULL || task->priority > best->priority) {
            best = task;
        }
    }
    return best;
}

static int any_future_wake(void)
{
    for (int i = 0; i < g_task_count; i++) {
        if (g_tasks[i].state == TASK_BLOCKED &&
            g_tasks[i].wake_tick != (TickType_t)0xFFFFFFFFu) {
            return 1;
        }
    }
    return 0;
}

static void tick_once(void)
{
    g_tick++;
    for (int i = 0; i < g_task_count; i++) {
        struct sim_task *task = &g_tasks[i];
        if (task->state == TASK_BLOCKED && task->wake_tick <= g_tick) {
            task->state = TASK_READY;
        }
    }
    if (g_wd_enabled && (TickType_t)(g_tick - g_wd_last_kick) > g_wd_timeout) {
        g_wd_trips++;
        g_stop_reason = SIM_STOP_WATCHDOG;
        g_running = 0;
    }
}

/* Pre-empt the running task if a higher-priority task is ready. Called at tick
 * boundaries, which is where a SysTick interrupt would do the same thing. */
static void preempt_if_needed(void)
{
    struct sim_task *next = pick_next();
    if (next != NULL && next->priority > g_current->priority) {
        struct sim_task *self = g_current;
        self->state = TASK_READY;
        g_preemptions++;
        swapcontext(&self->ctx, &g_sched_ctx);
        self->state = TASK_RUNNING;
    }
}

static void block_current(TickType_t wake_tick)
{
    struct sim_task *self = g_current;
    self->state = TASK_BLOCKED;
    self->wake_tick = wake_tick;
    swapcontext(&self->ctx, &g_sched_ctx);
    self->state = TASK_RUNNING;
}

/* --------------------------------------------------------------- priority */

static void recompute_priority(struct sim_task *task)
{
    UBaseType_t priority = task->base_priority;
    for (int i = 0; i < task->held_count; i++) {
        struct sim_sem *sem = task->held[i];
        for (int w = 0; w < sem->waiter_count; w++) {
            if (sem->waiters[w] != NULL && sem->waiters[w]->priority > priority) {
                priority = sem->waiters[w]->priority;
            }
        }
    }
    task->priority = priority;
}

static void inherit_priority(struct sim_task *holder, UBaseType_t priority)
{
    if (holder->priority < priority) {
        holder->priority = priority;
    }
}

static void remember_held(struct sim_task *task, struct sim_sem *sem)
{
    if (task->held_count < SIM_MAX_HELD) {
        task->held[task->held_count++] = sem;
    }
}

static void forget_held(struct sim_task *task, struct sim_sem *sem)
{
    for (int i = 0; i < task->held_count; i++) {
        if (task->held[i] == sem) {
            for (int j = i; j + 1 < task->held_count; j++) {
                task->held[j] = task->held[j + 1];
            }
            task->held_count--;
            return;
        }
    }
}

/* ------------------------------------------------------------------ tasks */

BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t stack_bytes,
                       void *argument, UBaseType_t priority, TaskHandle_t *created)
{
    (void)stack_bytes;
    if (g_task_count >= SIM_MAX_TASKS || fn == NULL) {
        return pdFAIL;
    }
    struct sim_task *task = &g_tasks[g_task_count];
    memset(task, 0, sizeof(*task));
    task->fn = fn;
    task->arg = argument;
    task->name = name;
    task->base_priority = priority;
    task->priority = priority;
    task->state = TASK_READY;
    task->stack = g_stacks[g_task_count];
    g_task_count++;
    if (created != NULL) {
        *created = task;
    }
    return pdPASS;
}

TickType_t xTaskGetTickCount(void)
{
    return g_tick;
}

TaskHandle_t xTaskGetCurrentTaskHandle(void)
{
    return g_current;
}

const char *pcTaskGetName(TaskHandle_t task)
{
    return (task != NULL) ? task->name : "";
}

UBaseType_t uxTaskPriorityGet(TaskHandle_t task)
{
    return (task != NULL) ? task->priority : 0u;
}

UBaseType_t uxTaskPriorityGetBase(TaskHandle_t task)
{
    return (task != NULL) ? task->base_priority : 0u;
}

void vTaskDelay(TickType_t ticks)
{
    if (g_current == NULL) {
        return;
    }
    if (ticks == 0u) {
        preempt_if_needed();
        return;
    }
    block_current(g_tick + ticks);
}

void vTaskWork(TickType_t ticks)
{
    for (TickType_t i = 0; i < ticks; i++) {
        if (!g_running) {
            return;
        }
        tick_once();
        if (!g_running) {
            return;
        }
        preempt_if_needed();
    }
}

int xTaskSchedulerRunning(void)
{
    return g_running;
}

void vTaskStopScheduler(void)
{
    if (g_current != NULL) {
        g_stop_reason = SIM_STOP_REQUESTED;
        g_running = 0;
        swapcontext(&g_current->ctx, &g_sched_ctx);
    } else {
        g_running = 0;
    }
}

static void sim_task_entry(void)
{
    struct sim_task *task = g_starting;
    task->fn(task->arg);
    task->state = TASK_DONE;
    swapcontext(&task->ctx, &g_sched_ctx);
}

void vTaskStartScheduler(void)
{
    g_running = 1;
    g_stop_reason = SIM_STOP_NONE;

    for (;;) {
        struct sim_task *next = pick_next();
        if (next == NULL) {
            if (!g_running) {
                break;
            }
            if (!any_future_wake()) {
                g_stop_reason = SIM_STOP_DEADLOCK;
                break;
            }
            tick_once();
            continue;
        }
        if (!next->started) {
            next->started = 1;
            getcontext(&next->ctx);
            next->ctx.uc_stack.ss_sp = next->stack;
            next->ctx.uc_stack.ss_size = SIM_STACK_BYTES;
            next->ctx.uc_link = NULL;
            g_starting = next;
            makecontext(&next->ctx, sim_task_entry, 0);
        }
        g_current = next;
        next->state = TASK_RUNNING;
        next->switches++;
        g_switches++;
        swapcontext(&g_sched_ctx, &next->ctx);
        g_current = NULL;
        if (!g_running) {
            break;
        }
    }
    g_running = 0;
    g_current = NULL;
}

/* ----------------------------------------------------------------- queues */

QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t item_size)
{
    if (length == 0u || item_size == 0u) {
        return NULL;
    }
    size_t bytes = (size_t)length * item_size;
    size_t aligned = (bytes + 7u) & ~(size_t)7u;
    if (g_arena_used + aligned > SIM_ARENA_BYTES) {
        return NULL;
    }
    for (int i = 0; i < SIM_MAX_QUEUES; i++) {
        struct sim_queue *queue = &g_queues[i];
        if (queue->used) {
            continue;
        }
        memset(queue, 0, sizeof(*queue));
        queue->used = 1;
        queue->storage = &g_arena[g_arena_used];
        g_arena_used += aligned;
        queue->length = length;
        queue->item_size = item_size;
        return queue;
    }
    return NULL;
}

UBaseType_t uxQueueMessagesWaiting(QueueHandle_t queue)
{
    return (queue != NULL) ? queue->count : 0u;
}

uint32_t uxQueueSendCount(QueueHandle_t queue)
{
    return (queue != NULL) ? queue->sends : 0u;
}

uint32_t uxQueueTimeoutCount(QueueHandle_t queue)
{
    return (queue != NULL) ? queue->timeouts : 0u;
}

BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait_ticks)
{
    if (queue == NULL || item == NULL) {
        return pdFAIL;
    }
    struct sim_task *self = g_current;
    TickType_t start = g_tick;

    for (;;) {
        if (queue->count < queue->length) {
            memcpy(queue->storage + (size_t)queue->head * queue->item_size, item,
                   queue->item_size);
            queue->head = (UBaseType_t)((queue->head + 1u) % queue->length);
            queue->count++;
            queue->sends++;
            for (int i = 0; i < queue->recv_waiters_count; i++) {
                wake(queue->recv_waiters[i]);
            }
            return pdTRUE;
        }
        if (wait_ticks == 0u ||
            (wait_ticks != portMAX_DELAY && (TickType_t)(g_tick - start) >= wait_ticks)) {
            queue->timeouts++;
            return pdFALSE;
        }
        if (queue->send_waiters_count < SIM_MAX_WAITERS) {
            queue->send_waiters[queue->send_waiters_count++] = self;
        }
        block_current((wait_ticks == portMAX_DELAY) ? (TickType_t)0xFFFFFFFFu
                                                    : start + wait_ticks);
        if (queue->send_waiters_count > 0) {
            queue->send_waiters[--queue->send_waiters_count] = NULL;
        }
    }
}

BaseType_t xQueueReceive(QueueHandle_t queue, void *out, TickType_t wait_ticks)
{
    if (queue == NULL || out == NULL) {
        return pdFAIL;
    }
    struct sim_task *self = g_current;
    TickType_t start = g_tick;

    for (;;) {
        if (queue->count > 0u) {
            memcpy(out, queue->storage + (size_t)queue->tail * queue->item_size,
                   queue->item_size);
            queue->tail = (UBaseType_t)((queue->tail + 1u) % queue->length);
            queue->count--;
            queue->receives++;
            for (int i = 0; i < queue->send_waiters_count; i++) {
                wake(queue->send_waiters[i]);
            }
            return pdTRUE;
        }
        if (wait_ticks == 0u ||
            (wait_ticks != portMAX_DELAY && (TickType_t)(g_tick - start) >= wait_ticks)) {
            queue->timeouts++;
            return pdFALSE;
        }
        if (queue->recv_waiters_count < SIM_MAX_WAITERS) {
            queue->recv_waiters[queue->recv_waiters_count++] = self;
        }
        block_current((wait_ticks == portMAX_DELAY) ? (TickType_t)0xFFFFFFFFu
                                                    : start + wait_ticks);
        if (queue->recv_waiters_count > 0) {
            queue->recv_waiters[--queue->recv_waiters_count] = NULL;
        }
    }
}

/* ------------------------------------------------------------- semaphores */

static struct sim_sem *alloc_sem(int is_mutex)
{
    for (int i = 0; i < SIM_MAX_SEMS; i++) {
        struct sim_sem *sem = &g_sems[i];
        if (sem->used) {
            continue;
        }
        memset(sem, 0, sizeof(*sem));
        sem->used = 1;
        sem->is_mutex = is_mutex;
        return sem;
    }
    return NULL;
}

SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    struct sim_sem *sem = alloc_sem(1);
    if (sem != NULL) {
        sem->count = 1; /* a mutex is available when it is created */
    }
    return sem;
}

SemaphoreHandle_t xSemaphoreCreateBinary(void)
{
    return alloc_sem(0);
}

TaskHandle_t xSemaphoreGetHolder(SemaphoreHandle_t sem)
{
    return (sem != NULL) ? sem->holder : NULL;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t sem, TickType_t wait_ticks)
{
    if (sem == NULL) {
        return pdFAIL;
    }
    struct sim_task *self = g_current;
    TickType_t start = g_tick;

    for (;;) {
        if (sem->count > 0) {
            sem->count = 0;
            sem->takes++;
            if (sem->is_mutex) {
                sem->holder = self;
                remember_held(self, sem);
            }
            return pdTRUE;
        }
        if (wait_ticks == 0u ||
            (wait_ticks != portMAX_DELAY && (TickType_t)(g_tick - start) >= wait_ticks)) {
            sem->timeouts++;
            return pdFALSE;
        }
        if (sem->waiter_count < SIM_MAX_WAITERS) {
            sem->waiters[sem->waiter_count++] = self;
        }
        if (sem->is_mutex && sem->holder != NULL) {
            inherit_priority(sem->holder, self->priority);
        }
        block_current((wait_ticks == portMAX_DELAY) ? (TickType_t)0xFFFFFFFFu
                                                    : start + wait_ticks);
        for (int i = 0; i < sem->waiter_count; i++) {
            if (sem->waiters[i] == self) {
                for (int j = i; j + 1 < sem->waiter_count; j++) {
                    sem->waiters[j] = sem->waiters[j + 1];
                }
                sem->waiter_count--;
                break;
            }
        }
    }
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t sem)
{
    if (sem == NULL) {
        return pdFAIL;
    }
    if (sem->is_mutex) {
        if (sem->holder != g_current) {
            return pdFAIL;
        }
        struct sim_task *holder = sem->holder;
        sem->holder = NULL;
        forget_held(holder, sem);
        recompute_priority(holder);
        sem->count = 1;
    } else {
        if (sem->count > 0) {
            return pdFAIL;
        }
        sem->count = 1;
    }
    sem->gives++;
    for (int i = 0; i < sem->waiter_count; i++) {
        wake(sem->waiters[i]);
    }
    return pdTRUE;
}
