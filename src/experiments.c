#include "experiments.h"

#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define RACE_THREADS 10
#define RACE_INCREMENTS 10000
#define DEADLOCK_WATCHDOG_MS 250
#define CONTENTION_HOLD_MS 100

static atomic_long unsynchronized_counter;
static atomic_long synchronized_counter;
static pthread_mutex_t synchronized_mutex = PTHREAD_MUTEX_INITIALIZER;
static volatile LONG race_start;

static void *unsynchronized_increment(void *arg) {
    (void)arg;
    while (InterlockedCompareExchange(&race_start, 0, 0) == 0) {
        SwitchToThread();
    }
    for (int i = 0; i < RACE_INCREMENTS; ++i) {
        long value = atomic_load_explicit(&unsynchronized_counter, memory_order_relaxed);
        if ((i & 31) == 0) {
            SwitchToThread();
        }
        atomic_store_explicit(&unsynchronized_counter, value + 1, memory_order_relaxed);
    }
    return NULL;
}

static void *synchronized_increment(void *arg) {
    (void)arg;
    while (InterlockedCompareExchange(&race_start, 0, 0) == 0) {
        SwitchToThread();
    }
    for (int i = 0; i < RACE_INCREMENTS; ++i) {
        pthread_mutex_lock(&synchronized_mutex);
        atomic_fetch_add_explicit(&synchronized_counter, 1, memory_order_relaxed);
        pthread_mutex_unlock(&synchronized_mutex);
    }
    return NULL;
}

static RaceResult run_race(void *(*worker)(void *), atomic_long *counter) {
    pthread_t threads[RACE_THREADS];
    int created = 0;
    LARGE_INTEGER start;
    LARGE_INTEGER end;
    LARGE_INTEGER frequency;
    RaceResult result = {0};
    result.expected = RACE_THREADS * RACE_INCREMENTS;
    atomic_store_explicit(counter, 0, memory_order_relaxed);
    InterlockedExchange(&race_start, 0);

    for (; created < RACE_THREADS; ++created) {
        if (pthread_create(&threads[created], NULL, worker, NULL) != 0) {
            break;
        }
    }
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&start);
    InterlockedExchange(&race_start, 1);
    for (int i = 0; i < created; ++i) {
        if (pthread_join(threads[i], NULL) != 0) {
            result.success = 0;
            return result;
        }
    }
    QueryPerformanceCounter(&end);
    result.actual = atomic_load_explicit(counter, memory_order_relaxed);
    result.difference = result.actual - result.expected;
    result.execution_ms = (double)(end.QuadPart - start.QuadPart) * 1000.0 /
                          (double)frequency.QuadPart;
    result.success = created == RACE_THREADS;
    return result;
}

RaceResult experiments_race_unsynchronized(void) {
    return run_race(unsynchronized_increment, &unsynchronized_counter);
}

RaceResult experiments_race_synchronized(void) {
    return run_race(synchronized_increment, &synchronized_counter);
}

typedef struct {
    pthread_mutex_t resource1;
    pthread_mutex_t resource2;
    pthread_mutex_t state_mutex;
    pthread_mutex_t gate_mutex;
    pthread_cond_t gate_cond;
    int gate_ready;
    int gate_open;
    char status_a[32];
    char status_b[32];
    char owner1[32];
    char owner2[32];
} DeadlockDemo;

typedef struct {
    DeadlockDemo *demo;
    int thread_a;
} DeadlockWorkerArgs;

static void set_deadlock_status(DeadlockDemo *demo, int thread_a,
                                const char *status) {
    pthread_mutex_lock(&demo->state_mutex);
    snprintf(thread_a ? demo->status_a : demo->status_b, 32, "%s", status);
    pthread_mutex_unlock(&demo->state_mutex);
}

static void *deadlock_worker(void *arg) {
    DeadlockWorkerArgs *worker = arg;
    DeadlockDemo *demo = worker->demo;
    int thread_a = worker->thread_a;
    pthread_mutex_t *held = thread_a ? &demo->resource1 : &demo->resource2;
    pthread_mutex_t *requested = thread_a ? &demo->resource2 : &demo->resource1;

    if (pthread_mutex_lock(held) != 0) {
        set_deadlock_status(demo, thread_a, "Lock error");
        return NULL;
    }
    pthread_mutex_lock(&demo->state_mutex);
    snprintf(thread_a ? demo->owner1 : demo->owner2, 32, "Thread %c",
             thread_a ? 'A' : 'B');
    pthread_mutex_unlock(&demo->state_mutex);

    pthread_mutex_lock(&demo->gate_mutex);
    ++demo->gate_ready;
    pthread_cond_broadcast(&demo->gate_cond);
    while (!demo->gate_open) {
        pthread_cond_wait(&demo->gate_cond, &demo->gate_mutex);
    }
    pthread_mutex_unlock(&demo->gate_mutex);

    set_deadlock_status(demo, thread_a,
                        thread_a ? "Waiting for Resource 2" : "Waiting for Resource 1");
    ULONGLONG deadline = GetTickCount64() + DEADLOCK_WATCHDOG_MS;
    int acquired = 0;
    while (GetTickCount64() < deadline) {
        int lock_result = pthread_mutex_trylock(requested);
        if (lock_result == 0) {
            acquired = 1;
            break;
        }
        if (lock_result != EBUSY) {
            set_deadlock_status(demo, thread_a, "Lock error");
            break;
        }
        Sleep(1);
    }

    if (acquired) {
        pthread_mutex_lock(&demo->state_mutex);
        snprintf(thread_a ? demo->owner2 : demo->owner1, 32, "Thread %c",
                 thread_a ? 'A' : 'B');
        pthread_mutex_unlock(&demo->state_mutex);
        pthread_mutex_unlock(requested);
    }
    pthread_mutex_unlock(held);
    pthread_mutex_lock(&demo->state_mutex);
    snprintf(thread_a ? demo->owner1 : demo->owner2, 32, "None");
    snprintf(thread_a ? demo->status_a : demo->status_b, 32,
             acquired ? "Completed" : "Released by watchdog");
    pthread_mutex_unlock(&demo->state_mutex);
    return NULL;
}

DeadlockResult experiments_deadlock(void) {
    DeadlockResult result = {0};
    DeadlockDemo demo;
    pthread_t thread_a;
    pthread_t thread_b;
    DeadlockWorkerArgs args_a = {&demo, 1};
    DeadlockWorkerArgs args_b = {&demo, 0};
    memset(&demo, 0, sizeof(demo));

    if (pthread_mutex_init(&demo.resource1, NULL) != 0 ||
        pthread_mutex_init(&demo.resource2, NULL) != 0 ||
        pthread_mutex_init(&demo.state_mutex, NULL) != 0 ||
        pthread_mutex_init(&demo.gate_mutex, NULL) != 0 ||
        pthread_cond_init(&demo.gate_cond, NULL) != 0) {
        return result;
    }
    snprintf(demo.status_a, sizeof(demo.status_a), "Acquiring Resource 1");
    snprintf(demo.status_b, sizeof(demo.status_b), "Acquiring Resource 2");
    snprintf(demo.owner1, sizeof(demo.owner1), "None");
    snprintf(demo.owner2, sizeof(demo.owner2), "None");

    int created_a = pthread_create(&thread_a, NULL, deadlock_worker, &args_a) == 0;
    int created_b = pthread_create(&thread_b, NULL, deadlock_worker, &args_b) == 0;
    if (created_a && created_b) {
        pthread_mutex_lock(&demo.gate_mutex);
        while (demo.gate_ready < 2) {
            pthread_cond_wait(&demo.gate_cond, &demo.gate_mutex);
        }
        demo.gate_open = 1;
        pthread_cond_broadcast(&demo.gate_cond);
        pthread_mutex_unlock(&demo.gate_mutex);

        ULONGLONG detect_deadline = GetTickCount64() + 100;
        int detected = 0;
        while (GetTickCount64() < detect_deadline) {
            pthread_mutex_lock(&demo.state_mutex);
            detected = strstr(demo.status_a, "Waiting") != NULL &&
                       strstr(demo.status_b, "Waiting") != NULL &&
                       strcmp(demo.owner1, "Thread A") == 0 &&
                       strcmp(demo.owner2, "Thread B") == 0;
            if (detected) {
                snprintf(result.thread_a_status, sizeof(result.thread_a_status),
                         "%s", demo.status_a);
                snprintf(result.thread_b_status, sizeof(result.thread_b_status),
                         "%s", demo.status_b);
                snprintf(result.resource_1_owner, sizeof(result.resource_1_owner),
                         "%s", demo.owner1);
                snprintf(result.resource_2_owner, sizeof(result.resource_2_owner),
                         "%s", demo.owner2);
                pthread_mutex_unlock(&demo.state_mutex);
                break;
            }
            pthread_mutex_unlock(&demo.state_mutex);
            Sleep(1);
        }
        snprintf(result.waiting_relationship, sizeof(result.waiting_relationship),
                 "A -> R2; B -> R1");
        result.circular_wait_detected = detected;
        pthread_join(thread_a, NULL);
        pthread_join(thread_b, NULL);
        result.success = detected;
    } else {
        pthread_mutex_lock(&demo.gate_mutex);
        demo.gate_open = 1;
        pthread_cond_broadcast(&demo.gate_cond);
        pthread_mutex_unlock(&demo.gate_mutex);
        if (created_a) pthread_join(thread_a, NULL);
        if (created_b) pthread_join(thread_b, NULL);
        snprintf(result.thread_a_status, sizeof(result.thread_a_status), "Thread creation failed");
        snprintf(result.thread_b_status, sizeof(result.thread_b_status), "Thread creation failed");
    }

    pthread_cond_destroy(&demo.gate_cond);
    pthread_mutex_destroy(&demo.gate_mutex);
    pthread_mutex_destroy(&demo.state_mutex);
    pthread_mutex_destroy(&demo.resource2);
    pthread_mutex_destroy(&demo.resource1);
    return result;
}

typedef struct {
    sem_t *stations;
    atomic_int *processing;
    atomic_int *waiting;
    pthread_mutex_t *gate_mutex;
    pthread_cond_t *gate_cond;
    int *gate_open;
    int *ready_count;
} ContentionArgs;

static void *contention_worker(void *arg) {
    ContentionArgs *worker = arg;
    pthread_mutex_lock(worker->gate_mutex);
    ++*worker->ready_count;
    pthread_cond_broadcast(worker->gate_cond);
    while (!*worker->gate_open) {
        pthread_cond_wait(worker->gate_cond, worker->gate_mutex);
    }
    pthread_mutex_unlock(worker->gate_mutex);

    atomic_fetch_add_explicit(worker->waiting, 1, memory_order_relaxed);
    int wait_result;
    do {
        wait_result = sem_wait(worker->stations);
    } while (wait_result != 0 && errno == EINTR);
    if (wait_result == 0) {
        atomic_fetch_sub_explicit(worker->waiting, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(worker->processing, 1, memory_order_relaxed);
        Sleep(CONTENTION_HOLD_MS);
        atomic_fetch_sub_explicit(worker->processing, 1, memory_order_relaxed);
        sem_post(worker->stations);
    } else {
        atomic_fetch_sub_explicit(worker->waiting, 1, memory_order_relaxed);
    }
    return NULL;
}

static ContentionResult run_contention(int workers, int stations) {
    ContentionResult result = {0};
    pthread_t *threads = NULL;
    sem_t semaphore;
    pthread_mutex_t gate_mutex;
    pthread_cond_t gate_cond;
    atomic_int processing = 0;
    atomic_int waiting = 0;
    int gate_open = 0;
    int ready_count = 0;
    int created = 0;
    ContentionArgs args;

    if (workers < 1 || workers > 64 || stations < 1 || stations > 64) {
        return result;
    }
    result.workers = workers;
    result.stations = stations;
    threads = calloc((size_t)workers, sizeof(*threads));
    if (threads == NULL || sem_init(&semaphore, 0, (unsigned)stations) != 0 ||
        pthread_mutex_init(&gate_mutex, NULL) != 0 ||
        pthread_cond_init(&gate_cond, NULL) != 0) {
        free(threads);
        return result;
    }
    args.stations = &semaphore;
    args.processing = &processing;
    args.waiting = &waiting;
    args.gate_mutex = &gate_mutex;
    args.gate_cond = &gate_cond;
    args.gate_open = &gate_open;
    args.ready_count = &ready_count;

    for (; created < workers; ++created) {
        if (pthread_create(&threads[created], NULL, contention_worker, &args) != 0) {
            break;
        }
    }
    if (created > 0) {
        pthread_mutex_lock(&gate_mutex);
        while (ready_count < created) {
            pthread_cond_wait(&gate_cond, &gate_mutex);
        }
        gate_open = 1;
        pthread_cond_broadcast(&gate_cond);
        pthread_mutex_unlock(&gate_mutex);

        ULONGLONG sample_deadline = GetTickCount64() + 50;
        int target_processing = workers < stations ? workers : stations;
        int target_waiting = workers - target_processing;
        while (GetTickCount64() < sample_deadline) {
            int current_processing = atomic_load_explicit(&processing, memory_order_relaxed);
            int current_waiting = atomic_load_explicit(&waiting, memory_order_relaxed);
            if (current_processing == target_processing && current_waiting == target_waiting) {
                break;
            }
            Sleep(1);
        }
    }
    result.processing = atomic_load_explicit(&processing, memory_order_relaxed);
    result.waiting = atomic_load_explicit(&waiting, memory_order_relaxed);
    for (int i = 0; i < created; ++i) {
        if (pthread_join(threads[i], NULL) != 0) {
            result.success = 0;
            free(threads);
            pthread_cond_destroy(&gate_cond);
            pthread_mutex_destroy(&gate_mutex);
            sem_destroy(&semaphore);
            return result;
        }
    }
    result.success = created == workers &&
                     result.processing <= stations &&
                     result.processing + result.waiting == workers;
    free(threads);
    pthread_cond_destroy(&gate_cond);
    pthread_mutex_destroy(&gate_mutex);
    sem_destroy(&semaphore);
    return result;
}

ContentionResult experiments_security_contention(int workers, int stations) {
    return run_contention(workers, stations);
}

ContentionResult experiments_conveyor_contention(int workers, int stations) {
    return run_contention(workers, stations);
}
