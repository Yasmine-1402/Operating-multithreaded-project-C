#ifndef WORKER_H
#define WORKER_H

#include "simulation.h"

void *producer_worker(void *arg);
void *security_worker(void *arg);
void *sorting_worker(void *arg);
void *conveyor_worker(void *arg);

#endif
