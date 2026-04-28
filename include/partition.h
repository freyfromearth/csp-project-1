#ifndef PARTITION_H
#define PARTITION_H

#include <stdint.h>
#include "config.h"

typedef struct {
    uint64_t key;
    uint64_t payload;
} tuple_t;

typedef struct {
    double secs;
    double mtuples_per_sec;
} bench_res_t;

int run_independent(const bench_cfg_t *cfg, const tuple_t *input, bench_res_t *res);
int run_concurrent(const bench_cfg_t *cfg, const tuple_t *input, bench_res_t *res);

#endif