#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>

int main(void) {
    sem_t semaphore;
    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

    if (sem_init(&semaphore, 0, 1) != 0) {
        return 2;
    }
    if (pthread_mutex_lock(&mutex) != 0) {
        return 3;
    }
    pthread_mutex_unlock(&mutex);
    sem_post(&semaphore);
    if (sem_wait(&semaphore) != 0) {
        return 4;
    }
    sem_destroy(&semaphore);
    puts("PTHREADS_AND_POSIX_SEMAPHORES_OK");
    return 0;
}
