#ifndef BAGGAGE_H
#define BAGGAGE_H

#include <stdint.h>

typedef enum {
    BAG_CREATED,
    BAG_WAITING_FOR_SECURITY,
    BAG_UNDER_INSPECTION,
    BAG_WAITING_FOR_SORTING,
    BAG_SORTING,
    BAG_WAITING_FOR_TRANSPORT,
    BAG_IN_TRANSIT,
    BAG_COMPLETED,
    BAG_REJECTED
} BagStatus;

typedef enum {
    FLIGHT_A,
    FLIGHT_B,
    FLIGHT_C
} FlightId;

typedef struct {
    uint64_t baggage_id;
    FlightId flight_id;
    double arrival_time;
    double inspection_start_time;
    double inspection_end_time;
    double sorting_start_time;
    double sorting_end_time;
    double transport_start_time;
    double completion_time;
    BagStatus status;
} Baggage;

const char *baggage_status_name(BagStatus status);
const char *baggage_flight_name(FlightId flight);

#endif
