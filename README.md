# Smart Airport Baggage Handling System

## Technology

- C17
- GTK 4
- Pthreads through winpthreads
- POSIX semaphores
- MSYS2 UCRT64

## Prerequisites

Install MSYS2, then open an MSYS2 UCRT64 terminal and run:

```bash
pacman -Syuu
pacman -S --needed mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-pkgconf \
  mingw-w64-ucrt-x86_64-make \
  mingw-w64-ucrt-x86_64-gtk4
```

Add `C:\msys64\ucrt64\bin` to your Windows `PATH`, restart VS Code, and launch the
MSYS2 UCRT64 shell for building.

## Build and run

```bash
cd "/c/Users/Yasmine Shehata/OneDrive/Desktop/carma/Operating multithreaded project C"
mingw32-make
./AirportBaggage_C.exe
```

Environment verification and synchronization probe:

```bash
mingw32-make env-check
mingw32-make probe
mingw32-make test
```

The experiments page reports:

- A 10-thread counter race (atomic load/store without a mutex compared with a
  mutex-protected increment), expected and observed values, difference, and
  elapsed time.
- A reproducible two-resource circular wait detected by a watchdog; timed
  retries release both threads instead of leaving a permanent deadlock.
- Security and conveyor semaphore contention, reporting active and waiting
  workers for the selected worker/station counts.

Analytics averages use the number of bags that actually completed each stage.
Inspection averages include rejected bags; throughput uses time since the
simulation starts.

## Architecture

Two check-in producers feed a bounded arrival queue. Security workers acquire
`security_semaphore`, inspect bags, and place accepted bags in the sorting queue.
Sorting workers assign flights and feed the bounded conveyor queue. Conveyor
workers acquire `conveyor_semaphore` and complete transport.

Queue operations use per-queue mutexes and not-empty/not-full condition variables.
Pause/resume uses a simulation condition variable. Shutdown broadcasts queue
conditions and releases semaphores so workers cannot remain blocked.

## Verified environment

- GCC 16.2.0, MSYS2 UCRT64
- GTK4 4.24.2
- Pthreads and POSIX semaphores successfully compiled and linked
- Probe output: `PTHREADS_AND_POSIX_SEMAPHORES_OK`
- Full application compiled with `mingw32-make`
- GTK executable launched and remained active in the event loop
- `mingw32-make test` passed the POSIX semaphore and OS experiment tests
- Simulation analytics integration test passed with bounded queues and one station

## Test status

The build and Pthreads/semaphore probe pass. The application includes runtime
controls for 10 and 100 baggage scenarios, restricted queue capacities, station
capacity changes, pause/resume, stop/reset, and the three OS experiment buttons.
All worker shutdown paths broadcast queue conditions and the stop/reset lifecycle
joins persistent worker threads before destroying synchronization resources.
