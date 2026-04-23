#include "../include/femto.h"
#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include <unistd.h>

/* -------------------------------------------------------------------------
 * Software timer subsystem
 *
 * A dedicated timer task fires callbacks at the requested period.
 * One-shot timers deactivate after firing; periodic timers reschedule.
 * ------------------------------------------------------------------------- */

static FemtoTimer  s_timers[FEMTO_MAX_TIMERS];
static int         s_timer_count = 0;
static pthread_mutex_t s_timer_lock = PTHREAD_MUTEX_INITIALIZER;

static void *timer_task(void *arg) {
    (void)arg;
    while (1) {
        struct timespec ts = { .tv_sec = 0,
                               .tv_nsec = FEMTO_TICK_MS * 1000000L };
        nanosleep(&ts, NULL);

        uint64_t now = femto_tick();

        pthread_mutex_lock(&s_timer_lock);
        for (int i = 0; i < s_timer_count; i++) {
            FemtoTimer *t = &s_timers[i];
            if (!t->active) continue;
            if (now >= t->next_fire_tick) {
                pthread_mutex_unlock(&s_timer_lock);

                if (t->callback) t->callback(t->arg);

                pthread_mutex_lock(&s_timer_lock);
                if (t->mode == TIMER_PERIODIC) {
                    t->next_fire_tick = now + t->period_ticks;
                } else {
                    t->active = 0;
                }
            }
        }
        pthread_mutex_unlock(&s_timer_lock);
    }
    return NULL;
}

/* Start the timer daemon -- called once during femto_init */
__attribute__((constructor))
static void timer_subsystem_init(void) {
    pthread_t tid;
    pthread_create(&tid, NULL, timer_task, NULL);
    pthread_detach(tid);
}

int timer_create_femto(const char *name, TimerMode mode, uint32_t period_ticks,
                       void (*cb)(void *), void *arg) {
    pthread_mutex_lock(&s_timer_lock);
    if (s_timer_count >= FEMTO_MAX_TIMERS) {
        pthread_mutex_unlock(&s_timer_lock);
        return -1;
    }
    int id = s_timer_count++;
    FemtoTimer *t = &s_timers[id];
    t->id           = id;
    t->mode         = mode;
    t->period_ticks = period_ticks;
    t->callback     = cb;
    t->arg          = arg;
    t->active       = 0;
    strncpy(t->name, name, FEMTO_TASK_NAME_LEN - 1);
    pthread_mutex_unlock(&s_timer_lock);
    return id;
}

void timer_start(int id) {
    if (id < 0 || id >= s_timer_count) return;
    pthread_mutex_lock(&s_timer_lock);
    s_timers[id].next_fire_tick = femto_tick() + s_timers[id].period_ticks;
    s_timers[id].active = 1;
    pthread_mutex_unlock(&s_timer_lock);
}

void timer_stop(int id) {
    if (id < 0 || id >= s_timer_count) return;
    pthread_mutex_lock(&s_timer_lock);
    s_timers[id].active = 0;
    pthread_mutex_unlock(&s_timer_lock);
}

void timer_reset(int id) {
    if (id < 0 || id >= s_timer_count) return;
    pthread_mutex_lock(&s_timer_lock);
    s_timers[id].next_fire_tick = femto_tick() + s_timers[id].period_ticks;
    pthread_mutex_unlock(&s_timer_lock);
}

void timer_destroy_femto(int id) {
    if (id < 0 || id >= s_timer_count) return;
    pthread_mutex_lock(&s_timer_lock);
    s_timers[id].active = 0;
    pthread_mutex_unlock(&s_timer_lock);
}
