#include "../include/femto.h"
#include <stdio.h>

/* -------------------------------------------------------------------------
 * Demo: Priority Inversion + Inheritance
 *
 * Classic scenario:
 *   LOW  task acquires a shared mutex and starts a long operation.
 *   HIGH task tries to acquire the same mutex and blocks.
 *   MED  task (no mutex dependency) would normally preempt LOW,
 *        causing HIGH to wait indefinitely -- priority inversion.
 *
 * femtoRTOS resolves this by temporarily boosting LOW's priority to
 * match HIGH's while LOW holds the contested mutex.
 * ------------------------------------------------------------------------- */

static FemtoMutex g_shared;

static void low_task(void *arg) {
    (void)arg;
    printf("[LOW ] running -- about to acquire shared mutex\n");
    mutex_lock(&g_shared);
    printf("[LOW ] mutex acquired -- doing long work...\n");
    femto_sleep(40);
    printf("[LOW ] work done -- releasing mutex\n");
    mutex_unlock(&g_shared);
    printf("[LOW ] mutex released\n");

    while (1) femto_sleep(100);
}

static void med_task(void *arg) {
    (void)arg;
    femto_sleep(5);
    printf("[MED ] started -- CPU intensive, no mutex\n");
    for (int i = 0; i < 4; i++) {
        printf("[MED ] busy tick %d\n", i + 1);
        femto_sleep(10);
    }
    printf("[MED ] finished\n");
    while (1) femto_sleep(100);
}

static void high_task(void *arg) {
    (void)arg;
    femto_sleep(8);
    printf("[HIGH] woke up -- trying to acquire shared mutex\n");
    mutex_lock(&g_shared);
    printf("[HIGH] mutex acquired -- critical work done\n");
    mutex_unlock(&g_shared);
    printf("[HIGH] finished\n");

    femto_dump_stats();
    femto_dump_trace("trace.csv");

    while (1) femto_sleep(100);
}

int main(void) {
    printf("=== femtoRTOS demo: priority inversion ===\n");
    printf("Watch [LOW] task get its priority raised when [HIGH] blocks.\n\n");

    femto_init();
    mutex_init(&g_shared);

    task_create("low",  low_task,  NULL, FEMTO_PRIO_LOW);
    task_create("med",  med_task,  NULL, FEMTO_PRIO_NORMAL);
    task_create("high", high_task, NULL, FEMTO_PRIO_HIGH);

    femto_start();
    return 0;
}
