#ifndef SIMULATION_H
#define SIMULATION_H

#include <pthread.h>
#include <semaphore.h>
#include <stddef.h>
#include <stdint.h>

#include "baggage.h"
#include "queue.h"
#include "synchronization.h"

typedef enum {
    SIM_IDLE,
    SIM_RUNNING,
    SIM_PAUSED,
    SIM_STOPPING,
    SIM_TERMINATED
} SimulationState;

typedef struct {
    int baggage_count;
    int producer_count;
    int security_count;
    int sorting_count;
    int conveyor_count;
    int arrival_capacity;
    int sorting_capacity;
    int conveyor_capacity;
    int security_stations;
    int conveyor_stations;
    int processing_ms;
    int inspection_failure_percent;
} SimulationConfig;

typedef struct {
    uint64_t generated;
    uint64_t completed;
    uint64_t rejected;
    uint64_t currently_processing;
    uint64_t max_queue_size;
    uint64_t inspected_count;
    uint64_t sorted_count;
    uint64_t transported_count;
    double inspection_time_sum;
    double sorting_time_sum;
    double transport_time_sum;
    double total_time_sum;
    double started_at;
    double elapsed_seconds;
} Statistics;

typedef struct {
    char name[32];
    char status[24];
    char activity[64];
    uint64_t baggage_id;
} WorkerInfo;

typedef struct Simulation Simulation;
typedef struct {
    Simulation *simulation;
    int index;
} WorkerArgs;

struct Simulation {
    SimulationConfig config;
    Statistics stats;
    SimulationState state;
    pthread_mutex_t state_mutex;
    PauseControl pause_control;
    BoundedQueue arrival_queue;
    BoundedQueue sorting_queue;
    BoundedQueue conveyor_queue;
    sem_t security_semaphore;
    sem_t conveyor_semaphore;
    pthread_t controller_thread;
    int controller_started;
    pthread_t *producer_threads;
    pthread_t *security_threads;
    pthread_t *sorting_threads;
    pthread_t *conveyor_threads;
    WorkerInfo *producer_info;
    WorkerInfo *security_info;
    WorkerInfo *sorting_info;
    WorkerInfo *conveyor_info;
    size_t baggage_record_count;
    Baggage *bags;
    uint64_t next_baggage_id;
    pthread_mutex_t baggage_mutex;
};

void simulation_config_defaults(SimulationConfig *config);
int simulation_init(Simulation *simulation, const SimulationConfig *config);
void simulation_destroy(Simulation *simulation);
int simulation_start(Simulation *simulation);
void simulation_pause(Simulation *simulation);
void simulation_resume(Simulation *simulation);
void simulation_stop(Simulation *simulation);
void simulation_reset(Simulation *simulation);
SimulationState simulation_get_state(Simulation *simulation);
void simulation_snapshot(Simulation *simulation, Statistics *stats, size_t *arrival,
                        size_t *sorting, size_t *conveyor);

#endif
