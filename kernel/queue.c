#include "../include/femto.h"
#include <stdlib.h>

/* -------------------------------------------------------------------------
 * Bounded FIFO message queue
 *
 * Producers block when the queue is full; consumers block when empty.
 * Supports optional timeout on both send and receive.
 * ------------------------------------------------------------------------- */

FemtoQueue *queue_create(int capacity) {
    FemtoQueue *q = (FemtoQueue *)malloc(sizeof(FemtoQueue));
    if (!q) return NULL;

    q->buffer = (void **)malloc(sizeof(void *) * capacity);
    if (!q->buffer) { free(q); return NULL; }

    q->head     = 0;
    q->tail     = 0;
    q->count    = 0;
    q->capacity = capacity;

    pthread_mutex_init(&q->lock, NULL);
    sem_init_femto(&q->not_empty, 0, capacity);
    sem_init_femto(&q->not_full,  capacity, capacity);

    return q;
}

FemtoStatus queue_send(FemtoQueue *q, void *item, uint32_t timeout_ticks) {
    if (!q) return FEMTO_ERR_INVALID;

    int rc = (timeout_ticks == 0)
             ? sem_timedwait_femto(&q->not_full, 1)
             : sem_timedwait_femto(&q->not_full, timeout_ticks);

    if (rc != FEMTO_OK) return FEMTO_ERR_TIMEOUT;

    pthread_mutex_lock(&q->lock);
    q->buffer[q->tail] = item;
    q->tail = (q->tail + 1) % q->capacity;
    q->count++;
    pthread_mutex_unlock(&q->lock);

    sem_post_femto(&q->not_empty);
    return FEMTO_OK;
}

FemtoStatus queue_recv(FemtoQueue *q, void **item, uint32_t timeout_ticks) {
    if (!q || !item) return FEMTO_ERR_INVALID;

    int rc = (timeout_ticks == 0)
             ? sem_timedwait_femto(&q->not_empty, 1)
             : sem_timedwait_femto(&q->not_empty, timeout_ticks);

    if (rc != FEMTO_OK) return FEMTO_ERR_TIMEOUT;

    pthread_mutex_lock(&q->lock);
    *item   = q->buffer[q->head];
    q->head = (q->head + 1) % q->capacity;
    q->count--;
    pthread_mutex_unlock(&q->lock);

    sem_post_femto(&q->not_full);
    return FEMTO_OK;
}

int queue_size(FemtoQueue *q) {
    if (!q) return 0;
    pthread_mutex_lock(&q->lock);
    int n = q->count;
    pthread_mutex_unlock(&q->lock);
    return n;
}

void queue_destroy(FemtoQueue *q) {
    if (!q) return;
    sem_destroy_femto(&q->not_empty);
    sem_destroy_femto(&q->not_full);
    pthread_mutex_destroy(&q->lock);
    free(q->buffer);
    free(q);
}
