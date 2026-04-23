#include "../include/femto.h"
#include <errno.h>
#include <time.h>

/* -------------------------------------------------------------------------
 * Counting semaphore backed by a pthread condvar
 * ------------------------------------------------------------------------- */

void sem_init_femto(FemtoSem *s, int initial, int max) {
    pthread_mutex_init(&s->lock, NULL);
    pthread_cond_init(&s->cond, NULL);
    s->count     = initial;
    s->max_count = max;
}

void sem_wait_femto(FemtoSem *s) {
    pthread_mutex_lock(&s->lock);
    while (s->count <= 0) {
        pthread_cond_wait(&s->cond, &s->lock);
    }
    s->count--;
    pthread_mutex_unlock(&s->lock);
}

int sem_timedwait_femto(FemtoSem *s, uint32_t timeout_ticks) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);

    uint64_t ns = (uint64_t)timeout_ticks * FEMTO_TICK_MS * 1000000ULL;
    ts.tv_sec  += ns / 1000000000ULL;
    ts.tv_nsec += ns % 1000000000ULL;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
    }

    pthread_mutex_lock(&s->lock);
    while (s->count <= 0) {
        int rc = pthread_cond_timedwait(&s->cond, &s->lock, &ts);
        if (rc == ETIMEDOUT) {
            pthread_mutex_unlock(&s->lock);
            return FEMTO_ERR_TIMEOUT;
        }
    }
    s->count--;
    pthread_mutex_unlock(&s->lock);
    return FEMTO_OK;
}

void sem_post_femto(FemtoSem *s) {
    pthread_mutex_lock(&s->lock);
    if (s->count < s->max_count) {
        s->count++;
        pthread_cond_signal(&s->cond);
    }
    pthread_mutex_unlock(&s->lock);
}

void sem_destroy_femto(FemtoSem *s) {
    pthread_mutex_destroy(&s->lock);
    pthread_cond_destroy(&s->cond);
}
