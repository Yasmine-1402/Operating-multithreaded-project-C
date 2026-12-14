#ifndef SYNCHRONIZATION_H
#define SYNCHRONIZATION_H

#include <pthread.h>

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    int paused;
    int stopping;
} PauseControl;

int pause_control_init(PauseControl *control);
void pause_control_destroy(PauseControl *control);
void pause_control_pause(PauseControl *control);
void pause_control_resume(PauseControl *control);
void pause_control_stop(PauseControl *control);
void pause_control_wait_if_paused(PauseControl *control);

#endif
