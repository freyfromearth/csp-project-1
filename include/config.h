#ifndef CONFIG_H
#define CONFIG_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    INDEPENDENT,
    CONCURRENT
} algo_t;

typedef struct {
    algo_t algo;
    int threads;
    int bits;
    size_t n_tuples;
    int pin_threads;
    int repeats;
    uint64_t seed;
} bench_cfg_t;

int parse_args(int argc, char **argv, bench_cfg_t *cfg);
void set_default_cfg(bench_cfg_t *cfg);
void print_cfg(const bench_cfg_t *cfg);
const char *algo_to_string(algo_t algo);

#endif