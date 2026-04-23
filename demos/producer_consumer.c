#include "../include/femto.h"
#include <stdio.h>
#include <stdlib.h>

/* -------------------------------------------------------------------------
 * Demo: Producer-Consumer with message queue and memory pool
 *
 * Three producers (different priorities) allocate fixed-size message
 * blocks from a pool and push them onto a shared queue.
 * Two consumers dequeue and process messages, then return blocks to
 * the pool.
 * ------------------------------------------------------------------------- */

#define QUEUE_DEPTH   8
#define POOL_BLOCKS   32
#define MSG_SIZE      64
#define RUN_SECONDS   5

typedef struct {
    int    producer_id;
    int    sequence;
    char   payload[MSG_SIZE - 8];
} Message;

static FemtoQueue *g_queue;
static FemtoPool   g_pool;

static void producer_task(void *arg) {
    int id  = (int)(intptr_t)arg;
    int seq = 0;

    while (1) {
        Message *msg = (Message *)pool_alloc(&g_pool);
        if (!msg) {
            femto_sleep(5);
            continue;
        }

        msg->producer_id = id;
        msg->sequence    = seq++;
        snprintf(msg->payload, sizeof(msg->payload),
                 "hello from producer %d", id);

        FemtoStatus s = queue_send(g_queue, msg, 20);
        if (s != FEMTO_OK) {
            pool_free(&g_pool, msg);
            fprintf(stderr, "[producer %d] queue full, dropped\n", id);
        } else {
            printf("[producer %d] sent msg #%d  (pool free: %d)\n",
                   id, msg->sequence, pool_free_count(&g_pool));
        }

        femto_sleep(10 + id * 5);
    }
}

static void consumer_task(void *arg) {
    int id = (int)(intptr_t)arg;

    while (1) {
        void *raw = NULL;
        FemtoStatus s = queue_recv(g_queue, &raw, 50);
        if (s != FEMTO_OK) continue;

        Message *msg = (Message *)raw;
        printf("[consumer %d] got msg from producer %d seq #%d: \"%s\"\n",
               id, msg->producer_id, msg->sequence, msg->payload);

        pool_free(&g_pool, msg);
        femto_sleep(3);
    }
}

static void watchdog_cb(void *arg) {
    (void)arg;
    printf("[watchdog] system alive  tick=%llu  queue_depth=%d  pool_free=%d\n",
           (unsigned long long)femto_tick(),
           queue_size(g_queue),
           pool_free_count(&g_pool));
}

int main(void) {
    printf("=== femtoRTOS demo: producer-consumer ===\n\n");

    femto_init();

    pool_init(&g_pool, sizeof(Message), POOL_BLOCKS);
    g_queue = queue_create(QUEUE_DEPTH);

    task_create("producer-hi",  producer_task, (void *)1, FEMTO_PRIO_HIGH);
    task_create("producer-med", producer_task, (void *)2, FEMTO_PRIO_NORMAL);
    task_create("producer-lo",  producer_task, (void *)3, FEMTO_PRIO_LOW);
    task_create("consumer-A",   consumer_task, (void *)1, FEMTO_PRIO_NORMAL);
    task_create("consumer-B",   consumer_task, (void *)2, FEMTO_PRIO_NORMAL);

    int wdog = timer_create_femto("watchdog", TIMER_PERIODIC, 100,
                                  watchdog_cb, NULL);
    timer_start(wdog);

    femto_start();

    /* Unreachable -- femto_start parks the main thread */
    queue_destroy(g_queue);
    pool_destroy(&g_pool);
    return 0;
}
