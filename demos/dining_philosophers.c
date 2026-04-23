#include "../include/femto.h"
#include <stdio.h>
#include <stdlib.h>

/* -------------------------------------------------------------------------
 * Demo: Dining Philosophers
 *
 * Five philosophers sit around a table. Each needs two forks (mutexes)
 * to eat. Deadlock is prevented by always acquiring the lower-numbered
 * fork first (resource ordering).
 * ------------------------------------------------------------------------- */

#define NUM_PHILOSOPHERS 5
#define EAT_TICKS       15
#define THINK_TICKS     20

static FemtoMutex g_forks[NUM_PHILOSOPHERS];

static const char *NAMES[] = {
    "Aristotle",
    "Plato",
    "Socrates",
    "Descartes",
    "Kant",
};

typedef struct {
    int id;
    int meals;
} PhilArgs;

static void philosopher_task(void *arg) {
    PhilArgs *p     = (PhilArgs *)arg;
    int id          = p->id;
    int left_fork   = id;
    int right_fork  = (id + 1) % NUM_PHILOSOPHERS;

    /* Resource ordering -- always grab the lower-indexed fork first */
    int first  = (left_fork < right_fork) ? left_fork  : right_fork;
    int second = (left_fork < right_fork) ? right_fork : left_fork;

    while (1) {
        printf("[%s] thinking...\n", NAMES[id]);
        femto_sleep(THINK_TICKS);

        printf("[%s] hungry, waiting for forks %d and %d\n",
               NAMES[id], first, second);

        mutex_lock(&g_forks[first]);
        printf("[%s] picked up fork %d\n", NAMES[id], first);

        mutex_lock(&g_forks[second]);
        printf("[%s] picked up fork %d -- eating meal #%d\n",
               NAMES[id], second, ++p->meals);

        femto_sleep(EAT_TICKS);

        mutex_unlock(&g_forks[second]);
        mutex_unlock(&g_forks[first]);
        printf("[%s] put down forks, back to thinking\n", NAMES[id]);
    }
}

static void stats_task(void *arg) {
    PhilArgs *phils = (PhilArgs *)arg;
    while (1) {
        femto_sleep(200);
        printf("\n--- meal counts ---\n");
        for (int i = 0; i < NUM_PHILOSOPHERS; i++) {
            printf("  %-12s %d meals\n", NAMES[i], phils[i].meals);
        }
        printf("---\n\n");
        femto_dump_stats();
    }
}

int main(void) {
    printf("=== femtoRTOS demo: dining philosophers ===\n\n");

    femto_init();

    for (int i = 0; i < NUM_PHILOSOPHERS; i++) {
        mutex_init(&g_forks[i]);
    }

    static PhilArgs args[NUM_PHILOSOPHERS];
    for (int i = 0; i < NUM_PHILOSOPHERS; i++) {
        args[i].id    = i;
        args[i].meals = 0;
        char name[FEMTO_TASK_NAME_LEN];
        snprintf(name, sizeof(name), "phil-%s", NAMES[i]);
        task_create(name, philosopher_task, &args[i], FEMTO_PRIO_NORMAL);
    }

    task_create("stats", stats_task, args, FEMTO_PRIO_LOW);

    femto_start();
    return 0;
}
