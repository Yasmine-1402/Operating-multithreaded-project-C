#include "simulation.h"

#include <stdio.h>
#include <windows.h>

int main(void) {
    SimulationConfig config;
    Simulation simulation;
    simulation_config_defaults(&config);
    config.baggage_count = 20;
    config.arrival_capacity = 2;
    config.sorting_capacity = 2;
    config.conveyor_capacity = 2;
    config.security_stations = 1;
    config.conveyor_stations = 1;
    config.processing_ms = 1;

    if (simulation_init(&simulation, &config) != 0 ||
        simulation_start(&simulation) != 0) {
        fprintf(stderr, "FAIL: simulation could not start\n");
        return 1;
    }

    Statistics stats = {0};
    size_t arrival = 0;
    size_t sorting = 0;
    size_t conveyor = 0;
    ULONGLONG deadline = GetTickCount64() + 10000;
    do {
        simulation_snapshot(&simulation, &stats, &arrival, &sorting, &conveyor);
        if (stats.completed + stats.rejected == (uint64_t)config.baggage_count) {
            break;
        }
        Sleep(5);
    } while (GetTickCount64() < deadline);

    int passed = stats.generated == 20 &&
                 stats.completed + stats.rejected == 20 &&
                 stats.currently_processing == 0 &&
                 stats.inspected_count == 20 &&
                 stats.sorted_count == stats.completed &&
                 stats.transported_count == stats.completed &&
                 stats.elapsed_seconds > 0.0 &&
                 stats.total_time_sum >= 0.0;
    simulation_stop(&simulation);
    simulation_reset(&simulation);

    if (!passed) {
        fprintf(stderr, "FAIL: expected all bags to reach terminal states with valid analytics"
                        " (generated=%llu completed=%llu rejected=%llu inspected=%llu)\n",
                (unsigned long long)stats.generated,
                (unsigned long long)stats.completed,
                (unsigned long long)stats.rejected,
                (unsigned long long)stats.inspected_count);
        return 1;
    }
    printf("PASS: %llu generated, %llu completed, %llu rejected; inspected=%llu sorted=%llu"
           " transported=%llu elapsed=%.3fs\n",
           (unsigned long long)stats.generated,
           (unsigned long long)stats.completed,
           (unsigned long long)stats.rejected,
           (unsigned long long)stats.inspected_count,
           (unsigned long long)stats.sorted_count,
           (unsigned long long)stats.transported_count,
           stats.elapsed_seconds);
    return 0;
}
