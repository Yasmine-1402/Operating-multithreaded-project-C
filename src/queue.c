#include "queue.h"

#include <stdlib.h>

int bounded_queue_init(BoundedQueue *queue, size_t capacity) {
    if (queue == NULL || capacity == 0) {
        return -1;
    }
    queue->items = calloc(capacity, sizeof(*queue->items));
    if (queue->items == NULL) {
        return -1;
    }
    queue->capacity = capacity;
    queue->head = 0;
    queue->tail = 0;
    queue->count = 0;
    queue->shutdown = 0;
    if (pthread_mutex_init(&queue->mutex, NULL) != 0 ||
        pthread_cond_init(&queue->not_empty, NULL) != 0 ||
        pthread_cond_init(&queue->not_full, NULL) != 0) {
        free(queue->items);
        queue->items = NULL;
        return -1;
    }
    return 0;
}

void bounded_queue_destroy(BoundedQueue *queue) {
    if (queue == NULL) {
        return;
    }
    pthread_mutex_destroy(&queue->mutex);
    pthread_cond_destroy(&queue->not_empty);
    pthread_cond_destroy(&queue->not_full);
    free(queue->items);
    queue->items = NULL;
}

int bounded_queue_push(BoundedQueue *queue, void *item) {
    pthread_mutex_lock(&queue->mutex);
    while (queue->count == queue->capacity && !queue->shutdown) {
        pthread_cond_wait(&queue->not_full, &queue->mutex);
    }
    if (queue->shutdown) {
        pthread_mutex_unlock(&queue->mutex);
        return -1;
    }
    queue->items[queue->tail] = item;
    queue->tail = (queue->tail + 1) % queue->capacity;
    ++queue->count;
    pthread_cond_signal(&queue->not_empty);
    pthread_mutex_unlock(&queue->mutex);
    return 0;
}

int bounded_queue_pop(BoundedQueue *queue, void **item) {
    pthread_mutex_lock(&queue->mutex);
    while (queue->count == 0 && !queue->shutdown) {
        pthread_cond_wait(&queue->not_empty, &queue->mutex);
    }
    if (queue->count == 0) {
        pthread_mutex_unlock(&queue->mutex);
        return -1;
    }
    *item = queue->items[queue->head];
    queue->items[queue->head] = NULL;
    queue->head = (queue->head + 1) % queue->capacity;
    --queue->count;
    pthread_cond_signal(&queue->not_full);
    pthread_mutex_unlock(&queue->mutex);
    return 0;
}

int bounded_queue_try_pop(BoundedQueue *queue, void **item) {
    pthread_mutex_lock(&queue->mutex);
    if (queue->count == 0) {
        pthread_mutex_unlock(&queue->mutex);
        return -1;
    }
    *item = queue->items[queue->head];
    queue->items[queue->head] = NULL;
    queue->head = (queue->head + 1) % queue->capacity;
    --queue->count;
    pthread_cond_signal(&queue->not_full);
    pthread_mutex_unlock(&queue->mutex);
    return 0;
}

void bounded_queue_shutdown(BoundedQueue *queue) {
    pthread_mutex_lock(&queue->mutex);
    queue->shutdown = 1;
    pthread_cond_broadcast(&queue->not_empty);
    pthread_cond_broadcast(&queue->not_full);
    pthread_mutex_unlock(&queue->mutex);
}

size_t bounded_queue_size(BoundedQueue *queue) {
    size_t size;
    pthread_mutex_lock(&queue->mutex);
    size = queue->count;
    pthread_mutex_unlock(&queue->mutex);
    return size;
}
