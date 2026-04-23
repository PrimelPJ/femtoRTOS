#include "../include/femto.h"

#include <stdio.h>

/* -------------------------------------------------------------------------
 * Priority-inheritance mutex
 *
 * When a high-priority task blocks waiting for a mutex held by a
 * lower-priority task, the owner's priority is temporarily raised to
 * that of the waiter -- preventing priority inversion.
 * ------------------------------------------------------------------------- */

void mutex_init(FemtoMutex *m) {
    pthread_mutex_init(&m->lock, NULL);
    m->owner            = NULL;
    m->owner_saved_prio = 0;
    m->locked           = 0;
}

void mutex_lock(FemtoMutex *m) {
    FemtoTask *self = femto_current_task();

    while (1) {
        pthread_mutex_lock(&m->lock);

        if (!m->locked) {
            /* Mutex is free -- acquire it */
            m->locked           = 1;
            m->owner            = self;
            m->owner_saved_prio = self ? self->priority : 0;
            pthread_mutex_unlock(&m->lock);
            return;
        }

        /* Mutex is held -- priority inheritance */
        if (self && m->owner && self->priority > m->owner->priority) {
            printf("[mutex] priority inheritance: %s raised to prio %d\n",
                   m->owner->name, self->priority);
            m->owner->priority = self->priority;
        }

        pthread_mutex_unlock(&m->lock);
        femto_yield();
    }
}

void mutex_unlock(FemtoMutex *m) {
    pthread_mutex_lock(&m->lock);

    if (m->owner) {
        /* Restore original priority */
        if (m->owner->priority != m->owner_saved_prio) {
            printf("[mutex] priority restored: %s back to prio %d\n",
                   m->owner->name, m->owner_saved_prio);
            m->owner->priority = m->owner_saved_prio;
        }
    }

    m->locked = 0;
    m->owner  = NULL;

    pthread_mutex_unlock(&m->lock);
}

void mutex_destroy(FemtoMutex *m) {
    pthread_mutex_destroy(&m->lock);
}
