#include "baggage.h"

const char *baggage_status_name(BagStatus status) {
    switch (status) {
        case BAG_CREATED: return "CREATED";
        case BAG_WAITING_FOR_SECURITY: return "WAITING_FOR_SECURITY";
        case BAG_UNDER_INSPECTION: return "UNDER_INSPECTION";
        case BAG_WAITING_FOR_SORTING: return "WAITING_FOR_SORTING";
        case BAG_SORTING: return "SORTING";
        case BAG_WAITING_FOR_TRANSPORT: return "WAITING_FOR_TRANSPORT";
        case BAG_IN_TRANSIT: return "IN_TRANSIT";
        case BAG_COMPLETED: return "COMPLETED";
        case BAG_REJECTED: return "REJECTED";
        default: return "UNKNOWN";
    }
}

const char *baggage_flight_name(FlightId flight) {
    switch (flight) {
        case FLIGHT_A: return "Flight A";
        case FLIGHT_B: return "Flight B";
        case FLIGHT_C: return "Flight C";
        default: return "Unknown";
    }
}
