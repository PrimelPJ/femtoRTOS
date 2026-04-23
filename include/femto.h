#ifndef FEMTO_H
#define FEMTO_H

#include <stdint.h>
#include <stddef.h>
#include <pthread.h>
#include <semaphore.h>

/* -------------------------------------------------------------------------
 * femtoRTOS  --  a minimal preemptive RTOS kernel for POSIX platforms
 *
 * Implements:
 *   - Priority-based preemptive scheduler (round-robin within same priority)
 *   - Fixed-block memory pool allocator (zero fragmentation)
 *   - Priority-inheritance mutex
 *   - Counting semaphore
 *   - Thread-safe message queue
 *   - Software timer subsystem
 *   - Kernel trace log (for Gantt chart generation)
 * ------------------------------------------------------------------------- */

/* ---------- configuration ------------------------------------------------ */

#define FEMTO_MAX_TASKS       16
#define FEMTO_MAX_TIMERS      16
#define FEMTO_MAX_POOLS        8
#define FEMTO_TASK_NAME_LEN   24
#define FEMTO_TICK_MS         10       /* scheduler tick in milliseconds     */
#define FEMTO_STACK_SIZE    (64*1024)  /* default task stack                 */
#define FEMTO_TRACE_CAPACITY 4096      /* max trace events before wrap       */

/* ---------- priorities --------------------------------------------------- */

#define FEMTO_PRIO_IDLE       0
#define FEMTO_PRIO_LOW        1
#define FEMTO_PRIO_NORMAL     2
#define FEMTO_PRIO_HIGH       3
#define FEMTO_PRIO_REALTIME   4
#define FEMTO_PRIO_MAX        4

/* ---------- return codes ------------------------------------------------- */

typedef enum {
    FEMTO_OK            =  0,
    FEMTO_ERR_FULL      = -1,
    FEMTO_ERR_TIMEOUT   = -2,
    FEMTO_ERR_INVALID   = -3,
    FEMTO_ERR_NOMEM     = -4,
    FEMTO_ERR_DEADLOCK  = -5,
} FemtoStatus;

/* ---------- task --------------------------------------------------------- */

typedef enum {
    TASK_READY    = 0,
    TASK_RUNNING  = 1,
    TASK_BLOCKED  = 2,
    TASK_SLEEPING = 3,
    TASK_DEAD     = 4,
} TaskState;

typedef struct FemtoTask {
    int              id;
    char             name[FEMTO_TASK_NAME_LEN];
    int              priority;
    TaskState        state;
    void           (*func)(void *arg);
    void            *arg;
    uint64_t         wake_tick;       /* for sleep/timeout               */
    uint64_t         run_ticks;       /* total ticks spent running        */
    uint64_t         created_tick;
    pthread_t        thread;
    sem_t            run_sem;         /* scheduler signals to unblock     */
    struct FemtoTask *next;           /* intrusive list link              */
} FemtoTask;

typedef int TaskHandle;

/* ---------- mutex -------------------------------------------------------- */

typedef struct {
    pthread_mutex_t  lock;
    FemtoTask       *owner;
    int              owner_saved_prio; /* for priority inheritance         */
    int              locked;
} FemtoMutex;

/* ---------- semaphore ---------------------------------------------------- */

typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t  cond;
    int             count;
    int             max_count;
} FemtoSem;

/* ---------- message queue ------------------------------------------------ */

typedef struct {
    void           **buffer;
    int              head;
    int              tail;
    int              count;
    int              capacity;
    pthread_mutex_t  lock;
    FemtoSem         not_empty;
    FemtoSem         not_full;
} FemtoQueue;

/* ---------- memory pool -------------------------------------------------- */

typedef struct PoolBlock {
    struct PoolBlock *next;
} PoolBlock;

typedef struct {
    uint8_t     *memory;
    PoolBlock   *free_list;
    size_t       block_size;
    int          total_blocks;
    int          free_blocks;
    pthread_mutex_t lock;
} FemtoPool;

/* ---------- software timer ----------------------------------------------- */

typedef enum {
    TIMER_ONE_SHOT  = 0,
    TIMER_PERIODIC  = 1,
} TimerMode;

typedef struct {
    int          id;
    char         name[FEMTO_TASK_NAME_LEN];
    TimerMode    mode;
    uint32_t     period_ticks;
    uint64_t     next_fire_tick;
    void       (*callback)(void *arg);
    void        *arg;
    int          active;
} FemtoTimer;

/* ---------- trace event -------------------------------------------------- */

typedef enum {
    TRACE_TASK_SWITCH  = 0,
    TRACE_TASK_CREATE  = 1,
    TRACE_TASK_SLEEP   = 2,
    TRACE_TASK_WAKE    = 3,
    TRACE_TASK_BLOCK   = 4,
    TRACE_TASK_UNBLOCK = 5,
    TRACE_TIMER_FIRE   = 6,
    TRACE_MUTEX_LOCK   = 7,
    TRACE_MUTEX_UNLOCK = 8,
    TRACE_SEM_WAIT     = 9,
    TRACE_SEM_POST     = 10,
} TraceEvent;

typedef struct {
    uint64_t   tick;
    TraceEvent event;
    int        task_id;
    char       detail[48];
} TraceEntry;

/* ---------- scheduler API ------------------------------------------------ */

void        femto_init(void);
void        femto_start(void);
uint64_t    femto_tick(void);
void        femto_yield(void);
void        femto_sleep(uint32_t ticks);
FemtoTask  *femto_current_task(void);
void        femto_dump_stats(void);
void        femto_dump_trace(const char *filename);

/* ---------- task API ----------------------------------------------------- */

TaskHandle  task_create(const char *name, void (*func)(void *), void *arg, int priority);
FemtoTask  *task_get(TaskHandle handle);
void        task_suspend(TaskHandle handle);
void        task_resume(TaskHandle handle);
void        task_set_priority(TaskHandle handle, int priority);
void        task_delete(TaskHandle handle);

/* ---------- mutex API ---------------------------------------------------- */

void   mutex_init(FemtoMutex *m);
void   mutex_lock(FemtoMutex *m);
void   mutex_unlock(FemtoMutex *m);
void   mutex_destroy(FemtoMutex *m);

/* ---------- semaphore API ------------------------------------------------ */

void   sem_init_femto(FemtoSem *s, int initial, int max);
void   sem_wait_femto(FemtoSem *s);
int    sem_timedwait_femto(FemtoSem *s, uint32_t timeout_ticks);
void   sem_post_femto(FemtoSem *s);
void   sem_destroy_femto(FemtoSem *s);

/* ---------- queue API ---------------------------------------------------- */

FemtoQueue *queue_create(int capacity);
FemtoStatus queue_send(FemtoQueue *q, void *item, uint32_t timeout_ticks);
FemtoStatus queue_recv(FemtoQueue *q, void **item, uint32_t timeout_ticks);
int         queue_size(FemtoQueue *q);
void        queue_destroy(FemtoQueue *q);

/* ---------- memory pool API ---------------------------------------------- */

FemtoStatus pool_init(FemtoPool *p, size_t block_size, int num_blocks);
void       *pool_alloc(FemtoPool *p);
void        pool_free(FemtoPool *p, void *ptr);
int         pool_free_count(FemtoPool *p);
void        pool_destroy(FemtoPool *p);

/* ---------- timer API ---------------------------------------------------- */

int  timer_create_femto(const char *name, TimerMode mode, uint32_t period_ticks,
                        void (*cb)(void *), void *arg);
void timer_start(int id);
void timer_stop(int id);
void timer_reset(int id);
void timer_destroy_femto(int id);

#endif /* FEMTO_H */
