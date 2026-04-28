#include <pthread.h>
#include <stdatomic.h>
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
    tuple_t **partition_outputs;
    atomic_size_t *partition_counts;
    size_t per_partition_capacity;
} concurrent_worker_args_t;

// Simple and deterministic partitioning rule (apply mixing function before mask)
static inline size_t get_partition(uint64_t key, int bits) {
    if (bits == 0) { return 0; }
    return key & (((size_t)1 << bits) - 1);
}

// Thread worker - for every tuple in the thread's slice this:
// computes destination partition
// atomically reserves the next free slot in the partition's shared buffer
// writes the tuple into the reserved spot
static void *concurrent_worker(void *arg) {
    concurrent_worker_args_t *worker = (concurrent_worker_args_t *)arg;

    if (worker->cfg->pin_threads) {
        if (pin_thread_to_cpu(worker->thread_id) != 0) {
            fprintf(stderr, "Concurrent worker %d failed to pin to CPU %d\n", worker->thread_id, worker->thread_id);
            return (void *)1;
        }
    }

    int bits = worker->cfg->bits;

    for (size_t i = worker->start_idx; i < worker->end_idx; i++) {
        tuple_t tup = worker->input[i];
        size_t p = get_partition(tup.key, bits);
        size_t partition_offset = atomic_fetch_add(&worker->partition_counts[p], 1);

        if (partition_offset >= worker->per_partition_capacity) {
            fprintf(stderr, "Concurrent output overflow in partition %zu\n", p);
            return (void *)1;
        }
        
        worker->partition_outputs[p][partition_offset] = tup;
    }

    return NULL;
}

// validate concurrent method output
static int validate_concurrent_output(const bench_cfg_t *cfg, tuple_t **partition_outputs, atomic_size_t *partition_counts) {
    size_t partitions = (size_t)1 << cfg->bits;
    size_t total_seen = 0;

    unsigned char *seen = calloc(cfg->n_tuples, sizeof(unsigned char));
    if (!seen) {
        fprintf(stderr, "Validation failed: could not allocate seen array\n");
        return -1;
    }

    for (size_t p = 0; p < partitions; p++) {
        size_t count = atomic_load(&partition_counts[p]);

        for (size_t i = 0; i < count; i++) {
            tuple_t tup = partition_outputs[p][i];
            size_t expected_partition = get_partition(tup.key, cfg->bits);
            if (expected_partition != p) {
                fprintf(stderr, "Validation failed: tuple stored in wrong partition"
                                "(stored=%zu, expected=%zu)\n", p, expected_partition);
                free(seen);
                return -1;
            }

            if (tup.payload >= cfg->n_tuples) {
                fprintf(stderr, "Validation failed: payload out of range "
                                "(payload=%llu, n_tuples=%zu)\n", (unsigned long long)tup.payload, cfg->n_tuples);
                free(seen);
                return -1;
            }

            if (seen[tup.payload]) {
                fprintf(stderr, "Validation failed: duplicate payload %llu\n", (unsigned long long)tup.payload);
                free(seen);
                return -1;
            }

            seen[tup.payload] = 1;
            total_seen++;
        }
    }

    if (total_seen != cfg->n_tuples) {
        fprintf(stderr, "Validation failed: saw %zu tuples, expected %zu\n", total_seen, cfg->n_tuples);
        free(seen);
        return -1;
    }

    for (size_t i = 0; i < cfg->n_tuples; i++) {
        if (!seen[i]) {
            fprintf(stderr, "Validation failed: missing tuple with payload %zu\n", i);
            free(seen);
            return -1;
        }
    }

    free(seen);
    return 0;
}

// free all shared storage used by concurrent method
static void free_concurrent_storage(size_t partitions, tuple_t **partition_outputs, atomic_size_t *partition_counts) {
    if (partition_outputs) {
        for (size_t p = 0; p < partitions; p++) {
            free(partition_outputs[p]);
        }
    }

    free(partition_outputs);
    free(partition_counts);
}

// split the input across "threads" worker threads
// give eall workers access to the same output buffer per partition
// use atomic counters so each worker reserves unique write positions
// time the partitioning work
// validate correctness
// compute throughput
int run_concurrent(const bench_cfg_t *cfg, const tuple_t *input, bench_res_t *res) {
    int threads = cfg->threads;
    size_t n = cfg->n_tuples;
    
    // bit shift guard
    if (cfg->bits < 0 || cfg->bits >= (int)(8 * sizeof(size_t))) {
        fprintf(stderr, "Invalid number of bits: %d\n", cfg->bits);
        return -1;
    }

    size_t partitions = (size_t)1 << cfg->bits;
    
    // this section assumes near-uniform partition sizes for the current and deterministic workload
    // may need to be updated later
    size_t per_partition_capacity = (n + partitions - 1) / partitions + 16;
    pthread_t *thread_ids = malloc(threads * sizeof(pthread_t));

    concurrent_worker_args_t *args = malloc(threads * sizeof(concurrent_worker_args_t));
    tuple_t **partition_outputs = malloc (partitions * sizeof(tuple_t *));
    atomic_size_t *partition_counts = malloc(partitions * sizeof(atomic_size_t));

    if (!thread_ids || !args || !partition_outputs || !partition_counts) {
        fprintf(stderr, "Allocation failed for concurrent method threads/args\n");
        free(thread_ids);
        free(args);
        free(partition_outputs);
        free(partition_counts);
        return -1;
    }

    // allocate one shared output buffer per partition and initialise the shared atomic write counter
    for (size_t p = 0; p < partitions; p++) {
        partition_outputs[p] = malloc(per_partition_capacity * sizeof(tuple_t));
        if (!partition_outputs[p]) {
            fprintf(stderr, "Allocation failed for concurrent partition buffer %zu\n", p);

            for (size_t i = 0; i < p; i++) {
                free(partition_outputs[i]);
            }

            free(thread_ids);
            free(args);
            free(partition_outputs);
            free(partition_counts);
            return -1;
        }

        atomic_init(&partition_counts[p], 0);
    }

    double start = now_secs();

    int threads_created = 0;

    for (int t = 0; t < threads; t++) {
        size_t start_idx = ((size_t)t * n) / threads;
        size_t end_idx = ((size_t)(t + 1) * n) / threads;

        args[t].cfg = cfg;
        args[t].input = input;
        args[t].start_idx = start_idx;
        args[t].end_idx = end_idx;
        args[t].thread_id = t;
        args[t].partition_outputs = partition_outputs;
        args[t].partition_counts = partition_counts;
        args[t].per_partition_capacity = per_partition_capacity;

        if (pthread_create(&thread_ids[t], NULL, concurrent_worker, &args[t]) != 0) {
            fprintf(stderr, "Failed to create concurrent worker %d\n", t);

            for (int i = 0; i < threads_created; i++) {
                pthread_join(thread_ids[i], NULL);
            }

            free_concurrent_storage(partitions, partition_outputs, partition_counts);
            free(thread_ids);
            free(args);
            return -1;
        }

        threads_created++;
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
        fprintf(stderr, "At least one Concurrent worker failed\n");
        free_concurrent_storage(partitions, partition_outputs, partition_counts);
        free(thread_ids);
        free(args);
        return -1;
    }

    // validate correctness outside the timed region
    if (validate_concurrent_output(cfg, partition_outputs, partition_counts) != 0) {
        free_concurrent_storage(partitions, partition_outputs, partition_counts);
        free(thread_ids);
        free(args);
        return -1;
    }

    res->secs = end - start;
    res->mtuples_per_sec = (double)n / res->secs / 1e6;

    free_concurrent_storage(partitions, partition_outputs, partition_counts);
    free(thread_ids);
    free(args);
    
    return -0;
}

// Placeholder
int run_concurrent_first_version(const bench_cfg_t *cfg, const tuple_t *input, bench_res_t *res) {
    (void)cfg;
    (void)input;
    res->secs = 0.0;
    res->mtuples_per_sec = 0.0;
    return 0;
}