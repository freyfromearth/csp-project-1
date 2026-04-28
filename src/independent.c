#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "partition.h"
#include "timing.h"
#include "affinity.h"

typedef struct {
    const bench_cfg_t *cfg;
    const tuple_t *input;
    size_t start_idx;
    size_t end_idx;
    int thread_id;
    tuple_t *output_base;
    size_t *partition_counts;
    size_t per_partition_capacity;
} independent_worker_args_t;

// Simple and deterministic partitioning rule (apply mixing function before mask)
static inline size_t get_partition(uint64_t key, int bits) {
    if (bits == 0) { return 0; }
    return key & (((size_t)1 << bits) - 1);
}

// Thread worker - for every tuple in the thread's slice this:
// computes partition p
// uses the thread's local count for partitions as a write index
// stores the tuple in the partitions reserved area
// increments local partition count
// (everything is thread-local, there's no contention)
static void *independent_worker(void *arg) {
    independent_worker_args_t *worker = (independent_worker_args_t *)arg;

    // if pinning is enabled, bind this worker thread to the logical CPU with matching ID
    if (worker->cfg->pin_threads) {
        if (pin_thread_to_cpu(worker->thread_id) != 0) {
            fprintf(stderr, "Independent worker %d failed to pin to CPU %d\n", worker->thread_id, worker->thread_id);
            return (void *)1;
        }
    }

    int bits = worker->cfg->bits;

    for (size_t i = worker->start_idx; i < worker->end_idx; i++) {
        tuple_t tup = worker->input[i];
        size_t p = get_partition(tup.key, bits);
        size_t partition_offset = worker->partition_counts[p];

        if (partition_offset >= worker->per_partition_capacity) {
            fprintf(stderr, "Independent output overflow in partition %zu\n", p);
            return (void *)1;
        }
        size_t total_offset = p * worker->per_partition_capacity + partition_offset;
        worker->output_base[total_offset] = tup;
        worker->partition_counts[p]++;
    }

    return NULL;
}

// actually functional (hopefully) second version
// slightly wasteful in memory

// split the input across "threads" worker threads
// give each worker its own thread-local output storage
// time the partitioning work
// verify that the total number of written tuples equals n_tuples
int run_independent(const bench_cfg_t *cfg, const tuple_t *input, bench_res_t *res) {
    int threads = cfg->threads;
    size_t n = cfg->n_tuples;
    
    // bit shift guard
    if (cfg->bits < 0 || cfg->bits >= (int)(8 * sizeof(size_t))) {
        fprintf(stderr, "Invalid number of bits: %d\n", cfg->bits);
        return -1;
    }

    size_t partitions = (size_t)1 << cfg->bits;
    
    // allocate thread handles and worker arg block per thread
    pthread_t *thread_ids = malloc(threads * sizeof(pthread_t));
    independent_worker_args_t *args = malloc(threads * sizeof(independent_worker_args_t));
    if (!thread_ids || !args) {
        fprintf(stderr, "Allocation failed for independent threads/args\n");
        free(thread_ids);
        free(args);
        return -1;
    }

    // sizing private output storage
    size_t tuples_per_thread = (n + threads - 1) / threads;

    // fixed capacity reservation for each partition within a threads local output
    size_t per_partition_capacity = (tuples_per_thread + partitions - 1) / partitions + 16;

    // output array private to thread t
    tuple_t **thread_outputs = malloc(threads * sizeof(tuple_t *));

    // per-partition counts owned privately by thread t
    size_t **thread_counts = malloc(threads * sizeof(size_t *));
    if (!thread_outputs || !thread_counts) {
        fprintf(stderr, "Allocation failed for output metadata");
        free(thread_ids);
        free(args);
        free(thread_outputs);
        free(thread_counts);
        return -1;
    }

    // allocate each thread's private output storage and partitions counters
    for (int t = 0; t < threads; t++) {
        thread_outputs[t] = malloc(partitions * per_partition_capacity * sizeof(tuple_t));
        thread_counts[t] = calloc(partitions, sizeof(size_t));

        if (!thread_outputs[t] || !thread_counts[t]) {
            fprintf(stderr, "Allocation failed for thread-local storage\n");
            for (int i = 0; i <= t; i++) {
                free(thread_outputs[i]);
                free(thread_counts[i]);
            }
            free(thread_ids);
            free(args);
            free(thread_outputs);
            free(thread_counts);
            return -1;
        }
    }

    // start timing just before thread creation
    double start = now_secs();

    // create worker threads - each worker getting a contiguous part of the input
    for (int t = 0; t < threads; t++) {
        size_t start_idx = (size_t)t * tuples_per_thread;
        size_t end_idx = start_idx + tuples_per_thread;
        if (end_idx > n) end_idx = n;
        if (start_idx > n) start_idx = n;

        args[t].cfg = cfg;
        args[t].input = input;
        args[t].start_idx = start_idx;
        args[t].end_idx = end_idx;
        args[t].thread_id = t;
        args[t].output_base = thread_outputs[t];
        args[t].partition_counts = thread_counts[t];
        args[t].per_partition_capacity = per_partition_capacity;

        if (pthread_create(&thread_ids[t], NULL, independent_worker, &args[t]) != 0) {
            fprintf(stderr, "Failed to create thread %d\n", t);
            for (int i = 0; i < t; i++) {
                pthread_join(thread_ids[i], NULL);
            }
            for (int i = 0; i < threads; i++) {
                free(thread_outputs[i]);
                free(thread_counts[i]);
            }
            free(thread_ids);
            free(args);
            free(thread_outputs);
            free(thread_counts);
            return -1;
        }
    }

    int worker_failed = 0;
    for (int t = 0; t < threads; t++) {
        void *retval = NULL;
        pthread_join(thread_ids[t], &retval);
        if (retval != NULL) {
            worker_failed = 1;
        }
    }

    double end = now_secs();

    if (worker_failed) {
        fprintf(stderr, "At least one independent worker is a failure\n");
        for (int t = 0; t < threads; t++) {
            free(thread_outputs[t]);
            free(thread_counts[t]);
        }
        free(thread_ids);
        free(args);
        free(thread_outputs);
        free(thread_counts);
        return -1;
    }

    // correctness check (decrepid)
    size_t total_written = 0;
    for (int t = 0; t < threads; t++) {
        for (size_t p = 0; p < partitions; p++) {
            total_written += thread_counts[t][p];
        }
    }

    if (total_written != n) {
        fprintf(stderr, "Mismatch: total_written=%zu, while expected=%zu\n", total_written, n);
        for (int t = 0; t < threads; t++) {
            free(thread_outputs[t]);
            free(thread_counts[t]);
        }
        free(thread_ids);
        free(args);
        free(thread_outputs);
        free(thread_counts);
        return -1;
    }

    // store benchmark results
    res->secs = end - start;
    res->mtuples_per_sec = (double)n / res->secs / 1e6;

    for (int t = 0; t < threads; t++) {
        free(thread_outputs[t]);
        free(thread_counts[t]);
    }
    free(thread_ids);
    free(args);
    free(thread_outputs);
    free(thread_counts);
    
    return 0;
}

// Placeholder
int run_independent_first_version(const bench_cfg_t *cfg, const tuple_t *input, bench_res_t *res) {
    (void)cfg;
    (void)input;
    res->secs = 0.0;
    res->mtuples_per_sec = 0.0;
    return 0;
}