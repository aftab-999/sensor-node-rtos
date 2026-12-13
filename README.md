# sensor-node-rtos: the engine node of the vehicle network

FreeRTOS-shaped four-task node on an STM32F103: the engine ECU of a small vehicle network, publishing a DBC-defined CAN frame, with the priority-inversion penalty measured both ways at boot.

The other half of `can-bus-lab`. That project is the bus seen from outside;
this one is one ECU on that bus, written as four RTOS tasks. The engine node
publishes `ENGINE_STATUS` (0x100: engine speed, coolant temperature, throttle)
using the same `dbc/vehicle.dbc` message set and the same generated codec, so a
frame built here is the frame the CAN project's dashboard decodes.

**Status: host model only.** Nothing here has run on a board or in a car. The
tasks are written against a FreeRTOS-shaped API, and `src/sim_sched.c`
implements that API for the host: tasks on their own stacks, a 1 ms tick,
pre-emptive priority scheduling, queues with blocking send and receive, mutexes
with priority inheritance, binary semaphores without it, and an independent
watchdog. It is a model of the kernel's behaviour, not the FreeRTOS kernel
itself, and the timings below are measurements of the model.

`make test` runs **72 checks** and they all pass.

## The four tasks

| task | priority | period | deadline | what it does |
|------|----------|--------|----------|--------------|
| publish | 4 | 20 ms | 50 ms on the lock | builds ENGINE_STATUS and sends it, holding the CAN lock |
| sample | 3 | 10 ms | one period | reads the engine signals, filters them, queues the latest value |
| diag | 2 | 50 ms | 100 ms | answers diagnostic requests, runs the controller self-test under the same lock |
| health | 1 | 10 ms | 10 ms | checks every deadline and kicks the independent watchdog |

The sample task hands values to the publish task through a queue (the queue
carries "latest sample", not a backlog: the publisher drains it). The diag task
receives requests from a queue the tester task fills and answers through a
second queue. The tester is part of the model, not of the node: it stands in
for the diagnostic tool at the other end of the bus.

## The priority-inversion measurement

The CAN controller is the shared resource, and a mutex guards it. The diag task
(priority 2) holds the lock for a 15-tick controller self-test while the publish
task (priority 4) needs it, and the sample task (priority 3) has 12 ticks of
filtering work that touches no shared resource. That middle task is what turns
a lock into an inversion.

Both runs are the same code with one line different: the lock is created as a
mutex in one, as a binary semaphore in the other. Measured on the host:

| lock | publish blocked | diag priority during the hold | diag held the lock |
|------|-----------------|-------------------------------|--------------------|
| mutex (priority inheritance) | **13 ms** | 4 (inherited from the waiter) | 15 ms |
| binary semaphore (no inheritance) | **25 ms** | 2 (its own) | 27 ms |

Both runs asked for the lock at tick 102. With the mutex the holder is lifted to
the waiter's priority, the medium-priority task cannot push in, and the
publisher waits for the self-test alone. With the semaphore the medium task
runs its 12 ticks in the middle, and the publisher waits 12 ms longer. The tests
assert both numbers, the inherited priority, and that the difference is exactly
the medium task's work.

These numbers were measured here, in this model. They are not the numbers from
the earlier version of this project and they are not a target measurement.

## Deadlines and the watchdog

The health task compares each task's last activity against its deadline. If the
publish task has not put a frame on the bus for 50 ms, it records the miss and
resets the node. The independent watchdog is a separate path: it is kicked by
the health task and trips from the tick if it is not kicked within 100 ms, so a
task that spins and starves the health task still resets the node. Both paths
are tested: a 400-tick spin trips the watchdog, and a CAN lock held for 215 ms
makes the health task reset the node on the missed deadline.

## What the tests prove, and what they do not

Proven on the host:

- Queue FIFO order, blocking receive, and a receive that times out on schedule.
- A mutex keeps a critical section to one task and lifts the holder's priority
  to the waiter's while it holds it; a binary semaphore does not.
- A higher-priority task pre-empts a running lower-priority one at a tick.
- In a 1000-tick drive the node takes 101 samples, publishes 50 frames with no
  gap over 20 ms, answers all 9 diagnostic requests inside 100 ms, and misses
  no deadline.
- The frame the node sends decodes with the DBC codec to the sampled values and
  carries `ENGINE_STATUS` at 0x100 with the DBC length.
- The inversion numbers above, both ways, with the inherited priority asserted.
- The watchdog trips on a spinning task, and the health task resets the node on
  a missed publish deadline.

Not proven, and not claimed:

- Anything on a board or in a car: no STM32, no FreeRTOS kernel, no CAN
  transceiver, no measurement on a target.
- Real kernel behaviour: this is a model with a 1 ms tick and one core. It does
  not model interrupt latency, tickless idle, the real scheduler's
  ready lists, or the FreeRTOS kernel's own priority-inheritance code.
- Real sensor values: the engine signals come from a deterministic ramp, not
  from a sensor.

## Run it
Use Ubuntu Linux with GCC, GNU Make and Python 3 installed. If needed,
install them with `sudo apt install build-essential python3`. Run these
commands from this `code` folder. No electronics are needed.

```
make test     # codegen drift check, then 72 host checks
make syntax   # -Wall -Wextra -Werror, no warnings
make sim      # every scenario, printed
make codegen  # regenerate the codecs from dbc/vehicle.dbc
```

## Layout

```
dbc/vehicle.dbc            the message set, shared with can-bus-lab
tools/dbcgen.py            DBC parser and C code generator
include/dbc_codecs.h       generated: ids, structs, codec prototypes
src/generated/dbc_codecs.c generated: pack/unpack, metadata
include/FreeRTOS.h         the API types and constants
include/task.h queue.h semphr.h   the API the firmware uses
include/sim_sched.h        model instrumentation: tick, watchdog, counters
include/can_periph.h       the CAN controller model: mailbox, self-test
include/engine_app.h       the node: tasks, queues, lock, statistics
src/sim_sched.c            the model: scheduler, queues, semaphores, watchdog
src/can_periph.c
src/engine_app.c           the four tasks
src/sim_main.c             scenario runner
tests/                     72 checks over the scheduler and the node
```

## Limits

- Never built, never flashed, never measured. There is no board and no car: every number here comes from a host model of the kernel, not from silicon.
- The timings are measurements of the model. Interrupt latency, stack depth and real execution time are not measured anywhere in this project.
- The circuit in `docs/` is an untested example of a CAN bench hookup, not a circuit this code has run on.
- The DBC and the generated codecs are shared with `can-bus-lab`, so a frame built here is the frame that project's dashboard decodes.

## Version note

This replaces the earlier sensor-node-rtos, which was a generic I2C sensor
pipeline. The four-task structure, the queues and the inversion measurement
carry over; the node is now the engine ECU of the vehicle network, publishing
the DBC message the CAN project decodes, with deadline monitoring and a
watchdog path. The inversion numbers were re-measured in this code and are not
the earlier ones.
