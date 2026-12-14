#include "worker.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <windows.h>

static double now_seconds(void) {
    LARGE_INTEGER frequency;
    LARGE_INTEGER value;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&value);
    return (double)value.QuadPart / (double)frequency.QuadPart;
}

static void set_worker_locked(WorkerInfo *info, const char *status,
                              const char *activity, uint64_t baggage_id) {
    strncpy(info->status, status, sizeof(info->status) - 1);
    info->status[sizeof(info->status) - 1] = '\0';
    strncpy(info->activity, activity, sizeof(info->activity) - 1);
    info->activity[sizeof(info->activity) - 1] = '\0';
    info->baggage_id = baggage_id;
}

static void set_worker(Simulation *simulation, WorkerInfo *info, const char *status,
                       const char *activity, uint64_t baggage_id) {
    pthread_mutex_lock(&simulation->baggage_mutex);
    set_worker_locked(info, status, activity, baggage_id);
    pthread_mutex_unlock(&simulation->baggage_mutex);
}

static void process_delay(Simulation *simulation) {
    if (simulation->config.processing_ms > 0) {
        Sleep((DWORD)simulation->config.processing_ms);
    }
}

void *producer_worker(void *arg) {
    WorkerArgs *worker = arg;
    Simulation *simulation = worker->simulation;
    int index = worker->index;
    WorkerInfo *info = &simulation->producer_info[index];
    snprintf(info->name, sizeof(info->name), "Producer %d", index + 1);
    set_worker(simulation, info, "WAITING", "Waiting for arrival slot", 0);
    free(worker);

    while (simulation_get_state(simulation) != SIM_STOPPING &&
           simulation_get_state(simulation) != SIM_TERMINATED) {
        pause_control_wait_if_paused(&simulation->pause_control);
        pthread_mutex_lock(&simulation->baggage_mutex);
        uint64_t produced = simulation->stats.generated;
        int should_produce = produced < (uint64_t)simulation->config.baggage_count;
        if (should_produce) {
            ++simulation->stats.generated;
            uint64_t id = simulation->next_baggage_id++;
            Baggage *bag = &simulation->bags[id - 1];
            bag->baggage_id = id;
            bag->flight_id = (FlightId)(rand() % 3);
            bag->arrival_time = now_seconds();
            bag->status = BAG_WAITING_FOR_SECURITY;
            ++simulation->stats.currently_processing;
            set_worker_locked(info, "PROCESSING", "Creating baggage", id);
            pthread_mutex_unlock(&simulation->baggage_mutex);
            if (bounded_queue_push(&simulation->arrival_queue, bag) != 0) {
                pthread_mutex_lock(&simulation->baggage_mutex);
                --simulation->stats.generated;
                bag->status = BAG_REJECTED;
                pthread_mutex_unlock(&simulation->baggage_mutex);
                break;
            }
            size_t arrival_size = bounded_queue_size(&simulation->arrival_queue);
            pthread_mutex_lock(&simulation->baggage_mutex);
            if (arrival_size > simulation->stats.max_queue_size) {
                simulation->stats.max_queue_size = arrival_size;
            }
            pthread_mutex_unlock(&simulation->baggage_mutex);
            set_worker(simulation, info, "WAITING", "Waiting for arrival slot", id);
            for (int i = 0; i <= index; ++i) process_delay(simulation);
        } else {
            pthread_mutex_unlock(&simulation->baggage_mutex);
            set_worker(simulation, info, "IDLE", "Production complete", 0);
            break;
        }
    }
    set_worker(simulation, info, "TERMINATED", "Stopped", 0);
    return NULL;
}

void *security_worker(void *arg) {
    WorkerArgs *worker = arg;
    Simulation *simulation = worker->simulation;
    int index = worker->index;
    WorkerInfo *info = &simulation->security_info[index];
    snprintf(info->name, sizeof(info->name), "Security %d", index + 1);
    set_worker(simulation, info, "WAITING", "Waiting for baggage", 0);
    free(worker);

    while (1) {
        pause_control_wait_if_paused(&simulation->pause_control);
        if (simulation_get_state(simulation) == SIM_STOPPING) break;
        set_worker(simulation, info, "WAITING", "Waiting for arrival queue", 0);
        Baggage *bag = NULL;
        if (bounded_queue_pop(&simulation->arrival_queue, (void **)&bag) != 0) break;
        pause_control_wait_if_paused(&simulation->pause_control);
        if (simulation_get_state(simulation) == SIM_STOPPING) {
            bounded_queue_push(&simulation->sorting_queue, bag);
            break;
        }
        set_worker(simulation, info, "WAITING", "Waiting for security station", bag->baggage_id);
        sem_wait(&simulation->security_semaphore);
        if (simulation_get_state(simulation) == SIM_STOPPING) {
            sem_post(&simulation->security_semaphore);
            break;
        }
        pthread_mutex_lock(&simulation->baggage_mutex);
        bag->status = BAG_UNDER_INSPECTION;
        bag->inspection_start_time = now_seconds();
        set_worker_locked(info, "PROCESSING", "Security station occupied", bag->baggage_id);
        pthread_mutex_unlock(&simulation->baggage_mutex);
        process_delay(simulation);
        int rejected = (rand() % 100) < simulation->config.inspection_failure_percent;
        pthread_mutex_lock(&simulation->baggage_mutex);
        bag->inspection_end_time = now_seconds();
        simulation->stats.inspection_time_sum +=
            bag->inspection_end_time - bag->inspection_start_time;
        ++simulation->stats.inspected_count;
        if (rejected) {
            bag->status = BAG_REJECTED;
            bag->completion_time = now_seconds();
            ++simulation->stats.rejected;
            --simulation->stats.currently_processing;
            simulation->stats.total_time_sum += bag->completion_time - bag->arrival_time;
            set_worker_locked(info, "PROCESSING", "Baggage rejected", bag->baggage_id);
        } else {
            bag->status = BAG_WAITING_FOR_SORTING;
        }
        pthread_mutex_unlock(&simulation->baggage_mutex);
        sem_post(&simulation->security_semaphore);
        if (!rejected) {
            pthread_mutex_lock(&simulation->baggage_mutex);
            bag->status = BAG_WAITING_FOR_SORTING;
            pthread_mutex_unlock(&simulation->baggage_mutex);
            bounded_queue_push(&simulation->sorting_queue, bag);
            size_t sorting_size = bounded_queue_size(&simulation->sorting_queue);
            pthread_mutex_lock(&simulation->baggage_mutex);
            if (sorting_size > simulation->stats.max_queue_size) {
                simulation->stats.max_queue_size = sorting_size;
            }
            pthread_mutex_unlock(&simulation->baggage_mutex);
        }
        set_worker(simulation, info, "WAITING", "Waiting for baggage", 0);
    }
    set_worker(simulation, info, "TERMINATED", "Stopped", 0);
    return NULL;
}

void *sorting_worker(void *arg) {
    WorkerArgs *worker = arg;
    Simulation *simulation = worker->simulation;
    int index = worker->index;
    WorkerInfo *info = &simulation->sorting_info[index];
    snprintf(info->name, sizeof(info->name), "Sorting %d", index + 1);
    set_worker(simulation, info, "WAITING", "Waiting for baggage", 0);
    free(worker);

    while (1) {
        pause_control_wait_if_paused(&simulation->pause_control);
        if (simulation_get_state(simulation) == SIM_STOPPING) break;
        Baggage *bag = NULL;
        if (bounded_queue_pop(&simulation->sorting_queue, (void **)&bag) != 0) break;
        pause_control_wait_if_paused(&simulation->pause_control);
        pthread_mutex_lock(&simulation->baggage_mutex);
        bag->status = BAG_SORTING;
        bag->sorting_start_time = now_seconds();
        set_worker_locked(info, "PROCESSING", "Assigning flight", bag->baggage_id);
        pthread_mutex_unlock(&simulation->baggage_mutex);
        process_delay(simulation);
        pthread_mutex_lock(&simulation->baggage_mutex);
        bag->sorting_end_time = now_seconds();
        bag->status = BAG_WAITING_FOR_TRANSPORT;
        simulation->stats.sorting_time_sum += bag->sorting_end_time - bag->sorting_start_time;
        ++simulation->stats.sorted_count;
        pthread_mutex_unlock(&simulation->baggage_mutex);
        if (bounded_queue_push(&simulation->conveyor_queue, bag) != 0) break;
        size_t conveyor_size = bounded_queue_size(&simulation->conveyor_queue);
        pthread_mutex_lock(&simulation->baggage_mutex);
        if (conveyor_size > simulation->stats.max_queue_size) {
            simulation->stats.max_queue_size = conveyor_size;
        }
        pthread_mutex_unlock(&simulation->baggage_mutex);
    }
    set_worker(simulation, info, "TERMINATED", "Stopped", 0);
    return NULL;
}

void *conveyor_worker(void *arg) {
    WorkerArgs *worker = arg;
    Simulation *simulation = worker->simulation;
    int index = worker->index;
    WorkerInfo *info = &simulation->conveyor_info[index];
    snprintf(info->name, sizeof(info->name), "Conveyor %d", index + 1);
    set_worker(simulation, info, "WAITING", "Waiting for baggage", 0);
    free(worker);

    while (1) {
        pause_control_wait_if_paused(&simulation->pause_control);
        if (simulation_get_state(simulation) == SIM_STOPPING) break;
        Baggage *bag = NULL;
        if (bounded_queue_pop(&simulation->conveyor_queue, (void **)&bag) != 0) break;
        set_worker(simulation, info, "WAITING", "Waiting for conveyor capacity", bag->baggage_id);
        sem_wait(&simulation->conveyor_semaphore);
        if (simulation_get_state(simulation) == SIM_STOPPING) {
            sem_post(&simulation->conveyor_semaphore);
            break;
        }
        pthread_mutex_lock(&simulation->baggage_mutex);
        bag->status = BAG_IN_TRANSIT;
        bag->transport_start_time = now_seconds();
        set_worker_locked(info, "PROCESSING", "Conveyor occupied", bag->baggage_id);
        pthread_mutex_unlock(&simulation->baggage_mutex);
        process_delay(simulation);
        pthread_mutex_lock(&simulation->baggage_mutex);
        bag->completion_time = now_seconds();
        bag->status = BAG_COMPLETED;
        ++simulation->stats.completed;
        --simulation->stats.currently_processing;
        simulation->stats.transport_time_sum += bag->completion_time - bag->transport_start_time;
        simulation->stats.total_time_sum += bag->completion_time - bag->arrival_time;
        ++simulation->stats.transported_count;
        pthread_mutex_unlock(&simulation->baggage_mutex);
        sem_post(&simulation->conveyor_semaphore);
        set_worker(simulation, info, "WAITING", "Waiting for baggage", 0);
    }
    set_worker(simulation, info, "TERMINATED", "Stopped", 0);
    return NULL;
}
