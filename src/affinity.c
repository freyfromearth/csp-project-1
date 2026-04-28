#define _GNU_SOURCE

#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <unistd.h>

#include "affinity.h"

// pin calling thread to exactle one logical cpu
// assumes Linux environment with pthread_setaffinity_np is available
// strict, fails instead of silently remapping
int pin_thread_to_cpu(int cpu_id) {
    // ask OS how many logical CPUs are currently online (help reject invalid indices cleanly)
    long ncpus = sysconf(_SC_NPROCESSORS_ONLN);
    if (ncpus <= 0) {
        fprintf(stderr, "pin_thread_to_cpu: failed to query CPU count");
        return -1;
    }

    // reject negative CPU ids or ids beyond available logical CPU range
    if (cpu_id < 0 || cpu_id >= ncpus) {
        fprintf(stderr, "pin_thread_to_cpu: invalid cpu_id=%d (online CPUs=%ld)\n", cpu_id, ncpus);
        return -1;
    }

    // build CPU set containing a singular CPU
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(cpu_id, &cpuset);

    // pin current thread to specified cpu set
    int rc = pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
    if (rc != 0) {
        fprintf(stderr, "pin_thread_to_cpu: pthread_setaffinity_np failed for cpu_id=%d\n", cpu_id);
        return -1;
    }

    return 0;
}