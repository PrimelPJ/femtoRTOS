#include "../include/femto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <assert.h>

/* -------------------------------------------------------------------------
 * Scheduler internals
 * ------------------------------------------------------------------------- */

static FemtoTask   s_tasks[FEMTO_MAX_TASKS];
static int         s_task_count   = 0;
static FemtoTask  *s_current      = NULL;
static uint64_t    s_tick         = 0;
static pthread_mutex_t s_sched_lock = PTHREAD_MUTEX_INITIALIZER;

/* Trace ring buffer */
static TraceEntry  s_trace[FEMTO_TRACE_CAPACITY];
static int         s_trace_head = 0;
static int         s_trace_count = 0;
static pthread_mutex_t s_trace_lock = PTHREAD_MUTEX_INITIALIZER;

/* Idle task */
static TaskHandle  s_idle_handle = -1;

/* -------------------------------------------------------------------------
 * Trace
 * ------------------------------------------------------------------------- */

static void trace_record(TraceEvent event, int task_id, const char *detail) {
    pthread_mutex_lock(&s_trace_lock);
    TraceEntry *e = &s_trace[s_trace_head % FEMTO_TRACE_CAPACITY];
    e->tick    = s_tick;
    e->event   = event;
    e->task_id = task_id;
    strncpy(e->detail, detail ? detail : "", sizeof(e->detail) - 1);
    s_trace_head++;
    if (s_trace_count < FEMTO_TRACE_CAPACITY) s_trace_count++;
    pthread_mutex_unlock(&s_trace_lock);
}

/* -------------------------------------------------------------------------
 * Timer tick (SIGALRM)
 * ------------------------------------------------------------------------- */

static void tick_handler(int sig) {
    (void)sig;
    s_tick++;
    /* Wake sleeping tasks whose deadline has arrived */
    for (int i = 0; i < s_task_count; i++) {
        FemtoTask *t = &s_tasks[i];
        if (t->state == TASK_SLEEPING && s_tick >= t->wake_tick) {
            t->state = TASK_READY;
            trace_record(TRACE_TASK_WAKE, t->id, t->name);
        }
    }
}

/* -------------------------------------------------------------------------
 * Find the highest-priority READY task (excluding current)
 * ------------------------------------------------------------------------- */

static FemtoTask *pick_next(void) {
    FemtoTask *best = NULL;
    for (int i = 0; i < s_task_count; i++) {
        FemtoTask *t = &s_tasks[i];
        if (t->state != TASK_READY) continue;
        if (best == NULL || t->priority > best->priority) best = t;
    }
    return best;
}

/* -------------------------------------------------------------------------
 * Scheduler thread -- runs independently, drives task switching
 * ------------------------------------------------------------------------- */

static void *scheduler_thread(void *arg) {
    (void)arg;
    while (1) {
        struct timespec ts = { .tv_sec = 0, .tv_nsec = FEMTO_TICK_MS * 1000000L };
        nanosleep(&ts, NULL);

        pthread_mutex_lock(&s_sched_lock);

        s_tick++;

        /* Wake sleeping tasks */
        for (int i = 0; i < s_task_count; i++) {
            FemtoTask *t = &s_tasks[i];
            if (t->state == TASK_SLEEPING && s_tick >= t->wake_tick) {
                t->state = TASK_READY;
                trace_record(TRACE_TASK_WAKE, t->id, t->name);
            }
        }

        /* Preempt current task if a higher-priority task is ready */
        FemtoTask *next = pick_next();
        if (next && s_current) {
            if (next->priority > s_current->priority &&
                s_current->state == TASK_RUNNING) {
                s_current->state = TASK_READY;
            }
        }

        /* Context switch */
        if (!s_current || s_current->state != TASK_RUNNING) {
            FemtoTask *candidate = pick_next();
            if (candidate) {
                candidate->state = TASK_RUNNING;
                s_current = candidate;
                trace_record(TRACE_TASK_SWITCH, candidate->id, candidate->name);
                sem_post(&candidate->run_sem);
            }
        }

        if (s_current) s_current->run_ticks++;

        pthread_mutex_unlock(&s_sched_lock);
    }
    return NULL;
}

/* -------------------------------------------------------------------------
 * Task wrapper -- each task thread runs through here
 * ------------------------------------------------------------------------- */

static void *task_entry(void *arg) {
    FemtoTask *task = (FemtoTask *)arg;

    /* Block until the scheduler gives us the run token */
    sem_wait(&task->run_sem);

    task->func(task->arg);

    pthread_mutex_lock(&s_sched_lock);
    task->state = TASK_DEAD;
    s_current   = NULL;
    pthread_mutex_unlock(&s_sched_lock);

    return NULL;
}

/* -------------------------------------------------------------------------
 * Public API -- scheduler
 * ------------------------------------------------------------------------- */

void femto_init(void) {
    memset(s_tasks, 0, sizeof(s_tasks));
    s_task_count = 0;
    s_tick       = 0;
    s_current    = NULL;
    printf("[femtoRTOS] kernel initialised (tick=%dms, max_tasks=%d)\n",
           FEMTO_TICK_MS, FEMTO_MAX_TASKS);
}

void femto_start(void) {
    /* Create the idle task */
    s_idle_handle = task_create("idle", NULL, NULL, FEMTO_PRIO_IDLE);

    /* Launch the scheduler thread */
    pthread_t sched;
    pthread_create(&sched, NULL, scheduler_thread, NULL);
    pthread_detach(sched);

    printf("[femtoRTOS] scheduler started -- %d task(s) registered\n",
           s_task_count);

    /* Park the main thread; the demo tasks drive execution */
    while (1) sleep(1);
}

uint64_t femto_tick(void) {
    return s_tick;
}

void femto_yield(void) {
    pthread_mutex_lock(&s_sched_lock);
    FemtoTask *self = femto_current_task();
    if (self && self->state == TASK_RUNNING) {
        self->state = TASK_READY;
        s_current   = NULL;
    }
    pthread_mutex_unlock(&s_sched_lock);

    /* Pause until rescheduled */
    if (self) sem_wait(&self->run_sem);
}

void femto_sleep(uint32_t ticks) {
    pthread_mutex_lock(&s_sched_lock);
    FemtoTask *self = femto_current_task();
    if (self) {
        self->state     = TASK_SLEEPING;
        self->wake_tick = s_tick + ticks;
        s_current       = NULL;
        trace_record(TRACE_TASK_SLEEP, self->id, self->name);
    }
    pthread_mutex_unlock(&s_sched_lock);

    if (self) sem_wait(&self->run_sem);
}

FemtoTask *femto_current_task(void) {
    pthread_t self = pthread_self();
    for (int i = 0; i < s_task_count; i++) {
        if (pthread_equal(s_tasks[i].thread, self)) return &s_tasks[i];
    }
    return NULL;
}

void femto_dump_stats(void) {
    printf("\n--- femtoRTOS task statistics (tick=%llu) ---\n",
           (unsigned long long)s_tick);
    printf("%-4s %-20s %-10s %-8s %s\n",
           "ID", "Name", "State", "Priority", "RunTicks");
    printf("%-4s %-20s %-10s %-8s %s\n",
           "--", "----", "-----", "--------", "--------");

    const char *state_names[] = {"READY","RUNNING","BLOCKED","SLEEPING","DEAD"};
    for (int i = 0; i < s_task_count; i++) {
        FemtoTask *t = &s_tasks[i];
        printf("%-4d %-20s %-10s %-8d %llu\n",
               t->id, t->name,
               state_names[t->state],
               t->priority,
               (unsigned long long)t->run_ticks);
    }
    printf("\n");
}

void femto_dump_trace(const char *filename) {
    FILE *f = fopen(filename, "w");
    if (!f) { perror("femto_dump_trace"); return; }

    fprintf(f, "tick,event,task_id,detail\n");

    int start = (s_trace_count < FEMTO_TRACE_CAPACITY)
                ? 0
                : s_trace_head % FEMTO_TRACE_CAPACITY;

    const char *event_names[] = {
        "TASK_SWITCH","TASK_CREATE","TASK_SLEEP","TASK_WAKE",
        "TASK_BLOCK","TASK_UNBLOCK","TIMER_FIRE","MUTEX_LOCK",
        "MUTEX_UNLOCK","SEM_WAIT","SEM_POST"
    };

    for (int i = 0; i < s_trace_count; i++) {
        TraceEntry *e = &s_trace[(start + i) % FEMTO_TRACE_CAPACITY];
        fprintf(f, "%llu,%s,%d,\"%s\"\n",
                (unsigned long long)e->tick,
                event_names[e->event],
                e->task_id,
                e->detail);
    }
    fclose(f);
    printf("[femtoRTOS] trace written to %s (%d events)\n",
           filename, s_trace_count);
}

/* -------------------------------------------------------------------------
 * Public API -- task management
 * ------------------------------------------------------------------------- */

TaskHandle task_create(const char *name, void (*func)(void *), void *arg,
                       int priority) {
    pthread_mutex_lock(&s_sched_lock);
    if (s_task_count >= FEMTO_MAX_TASKS) {
        pthread_mutex_unlock(&s_sched_lock);
        fprintf(stderr, "[femtoRTOS] task limit reached\n");
        return -1;
    }

    int id = s_task_count++;
    FemtoTask *t = &s_tasks[id];

    t->id           = id;
    t->priority     = priority;
    t->state        = (func == NULL) ? TASK_READY : TASK_READY;
    t->func         = func ? func : NULL;
    t->arg          = arg;
    t->run_ticks    = 0;
    t->created_tick = s_tick;
    strncpy(t->name, name, FEMTO_TASK_NAME_LEN - 1);

    sem_init(&t->run_sem, 0, 0);

    trace_record(TRACE_TASK_CREATE, id, name);

    if (func) {
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, FEMTO_STACK_SIZE);
        pthread_create(&t->thread, &attr, task_entry, t);
        pthread_attr_destroy(&attr);
    }

    pthread_mutex_unlock(&s_sched_lock);
    printf("[femtoRTOS] task created: id=%d name=%s prio=%d\n",
           id, name, priority);
    return id;
}

FemtoTask *task_get(TaskHandle h) {
    if (h < 0 || h >= s_task_count) return NULL;
    return &s_tasks[h];
}

void task_suspend(TaskHandle h) {
    FemtoTask *t = task_get(h);
    if (!t) return;
    pthread_mutex_lock(&s_sched_lock);
    t->state = TASK_BLOCKED;
    trace_record(TRACE_TASK_BLOCK, t->id, t->name);
    pthread_mutex_unlock(&s_sched_lock);
}

void task_resume(TaskHandle h) {
    FemtoTask *t = task_get(h);
    if (!t || t->state != TASK_BLOCKED) return;
    pthread_mutex_lock(&s_sched_lock);
    t->state = TASK_READY;
    trace_record(TRACE_TASK_UNBLOCK, t->id, t->name);
    pthread_mutex_unlock(&s_sched_lock);
}

void task_set_priority(TaskHandle h, int priority) {
    FemtoTask *t = task_get(h);
    if (!t) return;
    pthread_mutex_lock(&s_sched_lock);
    t->priority = priority;
    pthread_mutex_unlock(&s_sched_lock);
}

void task_delete(TaskHandle h) {
    FemtoTask *t = task_get(h);
    if (!t) return;
    pthread_mutex_lock(&s_sched_lock);
    t->state = TASK_DEAD;
    sem_post(&t->run_sem);
    pthread_mutex_unlock(&s_sched_lock);
}
