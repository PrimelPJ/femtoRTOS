# femtoRTOS

A minimal preemptive real-time operating system kernel written in C, targeting POSIX platforms (Linux, macOS).

Implements the core primitives you would find in a production RTOS like FreeRTOS or Zephyr: a priority-based preemptive scheduler, fixed-block memory pool allocator, priority-inheritance mutex, counting semaphore, bounded message queue, and a software timer subsystem. All behaviour is traced to a CSV log that a Python tool renders as a scheduling Gantt chart.

---

## Features

**Scheduler**
- Priority-based preemptive scheduling (five priority levels: IDLE through REALTIME)
- Round-robin within the same priority tier
- Cooperative `femto_yield()` and timed `femto_sleep(ticks)`
- Per-task run-tick accounting and live state dump

**Memory pool allocator**
- O(1) `pool_alloc` and `pool_free` using an intrusive free-list
- Zero fragmentation: all blocks are the same size
- Bounds and alignment checking on every `pool_free`

**Mutex**
- Priority inheritance: owner's priority is temporarily raised to match the highest-priority waiter, preventing priority inversion
- Automatic priority restore on unlock

**Counting semaphore**
- `sem_wait_femto` / `sem_post_femto` with optional tick-based timeout
- Backed by a POSIX condvar for efficient blocking

**Message queue**
- Bounded FIFO; producers block when full, consumers block when empty
- Configurable timeout on both send and receive paths

**Software timer**
- One-shot and periodic modes
- Dedicated timer thread; fires callbacks at the requested period

**Trace and visualisation**
- Ring-buffer trace log (4096 events, wraps) recording every context switch, sleep, wake, mutex acquire/release, and timer fire
- `femto_dump_trace("trace.csv")` writes the log at any time
- `tools/trace_viewer.py` parses the CSV and renders a Gantt-style SVG timeline

---

## Build

**Prerequisites:** GCC (or Clang), POSIX threads (`-pthread`), Python 3 (for the trace viewer).

```bash
# Clone
git clone https://github.com/PrimelPJ/femtoRTOS.git
cd femtoRTOS

# Build all demos
make

# Run a demo
make run-priority
```

---

## Demos

### Priority inversion
```bash
make run-priority
```
A LOW-priority task holds a shared mutex. A HIGH-priority task tries to acquire it and blocks. Without priority inheritance, a MED-priority task would preempt LOW indefinitely, starving HIGH. femtoRTOS detects the contention and raises LOW's priority to match HIGH's until the mutex is released.

After the demo finishes it writes `trace.csv` and you can visualise it:

```bash
python3 tools/trace_viewer.py trace.csv
# opens trace.svg in your browser
```

### Producer-Consumer
```bash
make run-producer
```
Three producers at different priorities allocate message blocks from a fixed memory pool and push them onto a shared queue. Two consumers dequeue and process messages. A watchdog timer fires every 100 ticks and prints pool and queue statistics.

### Dining Philosophers
```bash
make run-philosophers
```
Five philosopher tasks compete for five fork mutexes. Deadlock is prevented by resource ordering: each philosopher always acquires the lower-numbered fork first. A stats task prints meal counts every 200 ticks.

---

## Architecture

```
femtoRTOS/
├── include/
│   └── femto.h               -- all types, constants, and public API
├── kernel/
│   ├── scheduler.c           -- task control blocks, preemptive scheduler, trace
│   ├── mempool.c             -- fixed-block memory pool allocator
│   ├── mutex.c               -- priority-inheritance mutex
│   ├── semaphore.c           -- counting semaphore with timeout
│   ├── queue.c               -- bounded FIFO message queue
│   └── timer.c               -- software timer subsystem
├── demos/
│   ├── producer_consumer.c   -- queue + pool + timers
│   ├── dining_philosophers.c -- mutex + deadlock avoidance
│   └── priority_inversion.c  -- priority inheritance demonstration
├── tools/
│   └── trace_viewer.py       -- CSV to SVG Gantt chart renderer
└── Makefile
```

---

## Scheduling trace example

Running `make run-priority` then `python3 tools/trace_viewer.py trace.csv` produces a Gantt chart showing exactly which task ran during each kernel tick, with each task assigned its own colour-coded row.

---

## Concepts demonstrated

| Concept | Where |
|---|---|
| Preemptive multitasking | `kernel/scheduler.c` |
| Priority inversion + inheritance | `kernel/mutex.c`, `demos/priority_inversion.c` |
| O(1) memory allocation | `kernel/mempool.c` |
| Bounded-buffer problem | `kernel/queue.c`, `demos/producer_consumer.c` |
| Deadlock prevention via resource ordering | `demos/dining_philosophers.c` |
| Software timers | `kernel/timer.c` |
| Kernel trace and visualisation | `kernel/scheduler.c`, `tools/trace_viewer.py` |

---

## License

MIT
