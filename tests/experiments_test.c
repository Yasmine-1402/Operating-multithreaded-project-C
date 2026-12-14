#include "experiments.h"

#include <stdio.h>

int main(void) {
    RaceResult unsynchronized = experiments_race_unsynchronized();
    RaceResult synchronized = experiments_race_synchronized();
    DeadlockResult deadlock = experiments_deadlock();
    ContentionResult limited = experiments_security_contention(4, 2);
    ContentionResult excess_capacity = experiments_conveyor_contention(2, 4);

    int passed = 1;
    if (!unsynchronized.success || unsynchronized.expected != 100000) {
        fprintf(stderr, "FAIL: unsynchronized race experiment did not complete\n");
        passed = 0;
    }
    if (!synchronized.success || synchronized.actual != synchronized.expected) {
        fprintf(stderr, "FAIL: mutex race experiment counter was incorrect\n");
        passed = 0;
    }
    if (!deadlock.success || !deadlock.circular_wait_detected ||
        deadlock.resource_1_owner[0] == '\0' ||
        deadlock.resource_2_owner[0] == '\0') {
        fprintf(stderr, "FAIL: deadlock cycle was not detected with owners\n");
        passed = 0;
    }
    if (!limited.success || limited.processing > 2 ||
        limited.processing + limited.waiting != 4) {
        fprintf(stderr, "FAIL: 4 workers / 2 stations contention result invalid\n");
        passed = 0;
    }
    if (!excess_capacity.success || excess_capacity.processing > 4 ||
        excess_capacity.processing + excess_capacity.waiting != 2) {
        fprintf(stderr, "FAIL: 2 workers / 4 stations contention result invalid\n");
        passed = 0;
    }
    if (!passed) return 1;

    printf("PASS: synchronized counter = %ld; unsynchronized = %ld\n",
           synchronized.actual, unsynchronized.actual);
    printf("PASS: deadlock cycle detected (%s, %s)\n",
           deadlock.resource_1_owner, deadlock.resource_2_owner);
    printf("PASS: contention 4/2 = %d using, %d waiting; 2/4 = %d using, %d waiting\n",
           limited.processing, limited.waiting,
           excess_capacity.processing, excess_capacity.waiting);
    return 0;
}
