#ifndef QUEUE_H
#define QUEUE_H

#include <pthread.h>
#include <stddef.h>

typedef struct {
    void **items;
    size_t capacity;
    size_t head;
    size_t tail;
    size_t count;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
    int shutdown;
} BoundedQueue;

int bounded_queue_init(BoundedQueue *queue, size_t capacity);
void bounded_queue_destroy(BoundedQueue *queue);
int bounded_queue_push(BoundedQueue *queue, void *item);
int bounded_queue_pop(BoundedQueue *queue, void **item);
int bounded_queue_try_pop(BoundedQueue *queue, void **item);
void bounded_queue_shutdown(BoundedQueue *queue);
size_t bounded_queue_size(BoundedQueue *queue);

#endif
