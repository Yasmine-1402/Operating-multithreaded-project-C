#include "simulation.h"
#include "worker.h"

#include <stdlib.h>
#include <string.h>
#include <windows.h>

static double monotonic_seconds(void) {
    LARGE_INTEGER frequency;
    LARGE_INTEGER value;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&value);
    return (double)value.QuadPart / (double)frequency.QuadPart;
}

void simulation_config_defaults(SimulationConfig *config) {
    memset(config, 0, sizeof(*config));
    config->baggage_count = 50;
    config->producer_count = 2;
    config->security_count = 2;
    config->sorting_count = 2;
    config->conveyor_count = 2;
    config->arrival_capacity = 10;
    config->sorting_capacity = 10;
    config->conveyor_capacity = 10;
    config->security_stations = 2;
    config->conveyor_stations = 2;
    config->processing_ms = 100;
    config->inspection_failure_percent = 0;
}

int simulation_init(Simulation *simulation, const SimulationConfig *config) {
    memset(simulation, 0, sizeof(*simulation));
    simulation->config = *config;
    simulation->state = SIM_IDLE;
    simulation->next_baggage_id = 1;
    simulation->baggage_record_count = (size_t)config->baggage_count;
    simulation->bags = calloc(simulation->baggage_record_count, sizeof(*simulation->bags));
    if (simulation->bags == NULL) {
        return -1;
    }
    if (pthread_mutex_init(&simulation->state_mutex, NULL) != 0 ||
        pthread_mutex_init(&simulation->baggage_mutex, NULL) != 0 ||
        pause_control_init(&simulation->pause_control) != 0 ||
        bounded_queue_init(&simulation->arrival_queue, (size_t)config->arrival_capacity) != 0 ||
        bounded_queue_init(&simulation->sorting_queue, (size_t)config->sorting_capacity) != 0 ||
        bounded_queue_init(&simulation->conveyor_queue, (size_t)config->conveyor_capacity) != 0 ||
        sem_init(&simulation->security_semaphore, 0, (unsigned)config->security_stations) != 0 ||
        sem_init(&simulation->conveyor_semaphore, 0, (unsigned)config->conveyor_stations) != 0) {
        return -1;
    }
    simulation->producer_threads = calloc((size_t)config->producer_count, sizeof(pthread_t));
    simulation->security_threads = calloc((size_t)config->security_count, sizeof(pthread_t));
    simulation->sorting_threads = calloc((size_t)config->sorting_count, sizeof(pthread_t));
    simulation->conveyor_threads = calloc((size_t)config->conveyor_count, sizeof(pthread_t));
    simulation->producer_info = calloc((size_t)config->producer_count, sizeof(WorkerInfo));
    simulation->security_info = calloc((size_t)config->security_count, sizeof(WorkerInfo));
    simulation->sorting_info = calloc((size_t)config->sorting_count, sizeof(WorkerInfo));
    simulation->conveyor_info = calloc((size_t)config->conveyor_count, sizeof(WorkerInfo));
    simulation->stats.started_at = monotonic_seconds();
    return 0;
}

static void *simulation_controller(void *arg) {
    Simulation *simulation = arg;
    while (simulation_get_state(simulation) != SIM_STOPPING &&
           simulation_get_state(simulation) != SIM_TERMINATED) {
        Sleep(10);
    }
    for (int i = 0; i < simulation->config.producer_count; ++i)
        pthread_join(simulation->producer_threads[i], NULL);
    for (int i = 0; i < simulation->config.security_count; ++i)
        pthread_join(simulation->security_threads[i], NULL);
    for (int i = 0; i < simulation->config.sorting_count; ++i)
        pthread_join(simulation->sorting_threads[i], NULL);
    for (int i = 0; i < simulation->config.conveyor_count; ++i)
        pthread_join(simulation->conveyor_threads[i], NULL);
    pthread_mutex_lock(&simulation->state_mutex);
    simulation->state = SIM_TERMINATED;
    pthread_mutex_unlock(&simulation->state_mutex);
    return NULL;
}

int simulation_start(Simulation *simulation) {
    pthread_mutex_lock(&simulation->state_mutex);
    if (simulation->state != SIM_IDLE && simulation->state != SIM_TERMINATED) {
        pthread_mutex_unlock(&simulation->state_mutex);
        return -1;
    }
    simulation->state = SIM_RUNNING;
    simulation->stats.started_at = monotonic_seconds();
    pthread_mutex_unlock(&simulation->state_mutex);

    for (int i = 0; i < simulation->config.producer_count; ++i) {
        WorkerArgs *args = calloc(1, sizeof(*args));
        args->simulation = simulation;
        args->index = i;
        pthread_create(&simulation->producer_threads[i], NULL, producer_worker, args);
    }
    for (int i = 0; i < simulation->config.security_count; ++i) {
        WorkerArgs *args = calloc(1, sizeof(*args));
        args->simulation = simulation;
        args->index = i;
        pthread_create(&simulation->security_threads[i], NULL, security_worker, args);
    }
    for (int i = 0; i < simulation->config.sorting_count; ++i) {
        WorkerArgs *args = calloc(1, sizeof(*args));
        args->simulation = simulation;
        args->index = i;
        pthread_create(&simulation->sorting_threads[i], NULL, sorting_worker, args);
    }
    for (int i = 0; i < simulation->config.conveyor_count; ++i) {
        WorkerArgs *args = calloc(1, sizeof(*args));
        args->simulation = simulation;
        args->index = i;
        pthread_create(&simulation->conveyor_threads[i], NULL, conveyor_worker, args);
    }
    if (pthread_create(&simulation->controller_thread, NULL,
                       simulation_controller, simulation) != 0) {
        simulation_stop(simulation);
        return -1;
    }
    simulation->controller_started = 1;
    return 0;
}

void simulation_pause(Simulation *simulation) {
    pthread_mutex_lock(&simulation->state_mutex);
    if (simulation->state == SIM_RUNNING) {
        simulation->state = SIM_PAUSED;
        pause_control_pause(&simulation->pause_control);
    }
    pthread_mutex_unlock(&simulation->state_mutex);
}

void simulation_resume(Simulation *simulation) {
    pthread_mutex_lock(&simulation->state_mutex);
    if (simulation->state == SIM_PAUSED) {
        simulation->state = SIM_RUNNING;
        pause_control_resume(&simulation->pause_control);
    }
    pthread_mutex_unlock(&simulation->state_mutex);
}

void simulation_stop(Simulation *simulation) {
    pthread_mutex_lock(&simulation->state_mutex);
    if (simulation->state == SIM_STOPPING || simulation->state == SIM_TERMINATED) {
        pthread_mutex_unlock(&simulation->state_mutex);
        return;
    }
    simulation->state = SIM_STOPPING;
    pthread_mutex_unlock(&simulation->state_mutex);
    pause_control_stop(&simulation->pause_control);
    bounded_queue_shutdown(&simulation->arrival_queue);
    bounded_queue_shutdown(&simulation->sorting_queue);
    bounded_queue_shutdown(&simulation->conveyor_queue);
    for (int i = 0; i < simulation->config.security_stations; ++i) sem_post(&simulation->security_semaphore);
    for (int i = 0; i < simulation->config.conveyor_stations; ++i) sem_post(&simulation->conveyor_semaphore);
}

void simulation_reset(Simulation *simulation) {
    simulation_stop(simulation);
    if (simulation->controller_started) {
        pthread_join(simulation->controller_thread, NULL);
        simulation->controller_started = 0;
    }
    pthread_mutex_lock(&simulation->state_mutex);
    simulation->state = SIM_TERMINATED;
    pthread_mutex_unlock(&simulation->state_mutex);
    simulation_destroy(simulation);
}

void simulation_destroy(Simulation *simulation) {
    bounded_queue_destroy(&simulation->arrival_queue);
    bounded_queue_destroy(&simulation->sorting_queue);
    bounded_queue_destroy(&simulation->conveyor_queue);
    pause_control_destroy(&simulation->pause_control);
    pthread_mutex_destroy(&simulation->state_mutex);
    pthread_mutex_destroy(&simulation->baggage_mutex);
    sem_destroy(&simulation->security_semaphore);
    sem_destroy(&simulation->conveyor_semaphore);
    free(simulation->producer_threads);
    free(simulation->security_threads);
    free(simulation->sorting_threads);
    free(simulation->conveyor_threads);
    free(simulation->producer_info);
    free(simulation->security_info);
    free(simulation->sorting_info);
    free(simulation->conveyor_info);
    free(simulation->bags);
    memset(simulation, 0, sizeof(*simulation));
}

SimulationState simulation_get_state(Simulation *simulation) {
    SimulationState state;
    pthread_mutex_lock(&simulation->state_mutex);
    state = simulation->state;
    pthread_mutex_unlock(&simulation->state_mutex);
    return state;
}

void simulation_snapshot(Simulation *simulation, Statistics *stats, size_t *arrival,
                         size_t *sorting, size_t *conveyor) {
    pthread_mutex_lock(&simulation->baggage_mutex);
    *stats = simulation->stats;
    LARGE_INTEGER frequency;
    LARGE_INTEGER value;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&value);
    stats->elapsed_seconds = (double)value.QuadPart / (double)frequency.QuadPart -
                             stats->started_at;
    pthread_mutex_unlock(&simulation->baggage_mutex);
    *arrival = bounded_queue_size(&simulation->arrival_queue);
    *sorting = bounded_queue_size(&simulation->sorting_queue);
    *conveyor = bounded_queue_size(&simulation->conveyor_queue);
}
