CC := C:/msys64/ucrt64/bin/gcc.exe
PKG_CONFIG := C:/msys64/ucrt64/bin/pkg-config.exe

CFLAGS := -std=c17 -Wall -Wextra -pedantic -Iinclude -Igui
GTK_CFLAGS := $(shell $(PKG_CONFIG) --cflags gtk4)
GTK_LIBS := $(shell $(PKG_CONFIG) --libs gtk4)

CORE_SOURCES := src/main.c src/baggage.c src/queue.c src/synchronization.c \
                src/simulation.c src/worker.c src/experiments.c
GUI_SOURCES := gui/dashboard.c gui/controls.c gui/monitoring.c gui/gui_updates.c
TARGET := AirportBaggage_C.exe
PROBE := pthread_sem_probe.exe
EXPERIMENT_TEST := experiments_test.exe
SIMULATION_TEST := simulation_analytics_test.exe

.PHONY: all clean env-check probe experiments-test simulation-test test

all: $(TARGET)

$(TARGET): $(CORE_SOURCES) $(GUI_SOURCES)
	$(CC) $(CFLAGS) $(GTK_CFLAGS) $(CORE_SOURCES) $(GUI_SOURCES) $(GTK_LIBS) -pthread -o $(TARGET)

env-check:
	$(CC) --version
	$(PKG_CONFIG) --modversion gtk4

probe: tests/pthread_sem_probe.c
	$(CC) -std=c17 -Wall -Wextra -pedantic tests/pthread_sem_probe.c -pthread -o $(PROBE)
	./$(PROBE)

test: probe experiments-test simulation-test

experiments-test: tests/experiments_test.c src/experiments.c include/experiments.h
	$(CC) -std=c17 -Wall -Wextra -pedantic -Iinclude tests/experiments_test.c src/experiments.c -pthread -o $(EXPERIMENT_TEST)
	./$(EXPERIMENT_TEST)

simulation-test: tests/simulation_analytics_test.c src/simulation.c src/worker.c \
                 src/baggage.c src/queue.c src/synchronization.c
	$(CC) -std=c17 -Wall -Wextra -pedantic -Iinclude tests/simulation_analytics_test.c \
		src/simulation.c src/worker.c src/baggage.c src/queue.c src/synchronization.c \
		-pthread -o $(SIMULATION_TEST)
	./$(SIMULATION_TEST)

clean:
	C:/msys64/usr/bin/rm.exe -f $(TARGET) $(PROBE) $(EXPERIMENT_TEST) $(SIMULATION_TEST) trivial.exe trivial.c
