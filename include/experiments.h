#ifndef EXPERIMENTS_H
#define EXPERIMENTS_H

typedef struct {
    long expected;
    long actual;
    long difference;
    double execution_ms;
    int success;
} RaceResult;

typedef struct {
    char thread_a_status[32];
    char thread_b_status[32];
    char resource_1_owner[32];
    char resource_2_owner[32];
    char waiting_relationship[64];
    int circular_wait_detected;
    int success;
} DeadlockResult;

typedef struct {
    int workers;
    int stations;
    int processing;
    int waiting;
    int success;
} ContentionResult;

RaceResult experiments_race_unsynchronized(void);
RaceResult experiments_race_synchronized(void);
DeadlockResult experiments_deadlock(void);
ContentionResult experiments_security_contention(int workers, int stations);
ContentionResult experiments_conveyor_contention(int workers, int stations);

#endif
