#include "synchronization.h"

int pause_control_init(PauseControl *control) {
    control->paused = 0;
    control->stopping = 0;
    if (pthread_mutex_init(&control->mutex, NULL) != 0) {
        return -1;
    }
    if (pthread_cond_init(&control->cond, NULL) != 0) {
        pthread_mutex_destroy(&control->mutex);
        return -1;
    }
    return 0;
}

void pause_control_destroy(PauseControl *control) {
    pthread_cond_destroy(&control->cond);
    pthread_mutex_destroy(&control->mutex);
}

void pause_control_pause(PauseControl *control) {
    pthread_mutex_lock(&control->mutex);
    control->paused = 1;
    pthread_mutex_unlock(&control->mutex);
}

void pause_control_resume(PauseControl *control) {
    pthread_mutex_lock(&control->mutex);
    control->paused = 0;
    pthread_cond_broadcast(&control->cond);
    pthread_mutex_unlock(&control->mutex);
}

void pause_control_stop(PauseControl *control) {
    pthread_mutex_lock(&control->mutex);
    control->stopping = 1;
    control->paused = 0;
    pthread_cond_broadcast(&control->cond);
    pthread_mutex_unlock(&control->mutex);
}

void pause_control_wait_if_paused(PauseControl *control) {
    pthread_mutex_lock(&control->mutex);
    while (control->paused && !control->stopping) {
        pthread_cond_wait(&control->cond, &control->mutex);
    }
    pthread_mutex_unlock(&control->mutex);
}
