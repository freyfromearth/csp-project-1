#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"

static int parse_algo(const char *s, algo_t *algo) {
    if (strcmp(s, "independent") == 0) {
        *algo = INDEPENDENT;
        return 0;
    }
    if (strcmp(s, "concurrent") == 0) {
        *algo = CONCURRENT;
        return 0;
    }
    return -1;
}

const char *algo_to_string(algo_t algo) {
    switch (algo) {
        case INDEPENDENT: return "independent";
        case CONCURRENT: return "concurrent";
        default: return "unknown";
    }
}

void set_default_cfg(bench_cfg_t *cfg) {
    cfg->algo = INDEPENDENT;
    cfg->threads = 1;
    cfg->bits = 4;
    cfg->n_tuples = 1 << 20;
    cfg->pin_threads = 0;
    cfg->repeats = 3;
    cfg->seed = 42;
}

void print_cfg(const bench_cfg_t *cfg) {
    printf("Configuration:\n");
    printf("algo        = %s\n", algo_to_string(cfg->algo));
    printf("threads     = %d\n", cfg->threads);
    printf("bits        = %d\n", cfg->bits);
    printf("n_tuples    = %zu\n", cfg->n_tuples);
    printf("pin         = %d\n", cfg->pin_threads);
    printf("repeats     = %d\n", cfg->repeats);
    printf("seed        = %llu\n", (unsigned long long)cfg->seed);
}

int parse_args(int argc, char **argv, bench_cfg_t *cfg) {
    set_default_cfg(cfg);

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--algo") == 0) {
            if (i + 1 >= argc || parse_algo(argv[i + 1], &cfg->algo) != 0) {
                fprintf(stderr, "Bad value for --algo\n");
                return -1;
            }
            i++;
        } else if (strcmp(argv[i], "--threads") == 0) {
            if (i + 1 >= argc) return -1;
            cfg->threads = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--bits") == 0) {
            if (i + 1 >= argc) return -1;
            cfg->bits = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--n") == 0) {
            if (i + 1 >= argc) return -1;
            cfg->n_tuples = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--pin") == 0) {
            if (i + 1 >= argc) return -1;
            cfg->pin_threads = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--repeats") == 0) {
            if (i + 1 >= argc) return -1;
            cfg->repeats = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--seed") == 0) {
            if (i + 1 >= argc) return -1;
            cfg->seed = strtoull(argv[++i], NULL, 10);
        } else {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            return -1;
        }
    }

    if (cfg->threads <= 0) {
        fprintf(stderr, "threads must be > 0\n");
        return -1;
    }
    if (cfg->bits < 0) {
        fprintf(stderr, "bits must be >= 0\n");
        return -1;
    }
    if (cfg->n_tuples == 0) {
        fprintf(stderr, "n must be > 0\n");
        return -1;
    }
    if (cfg->repeats <= 0) {
        fprintf(stderr, "repeats must be > 0\n");
        return -1;
    }
    if (cfg->pin_threads != 0 && cfg->pin_threads != 1) {
        fprintf(stderr, "pin must be 0 or 1\n");
        return -1;
    }

    return 0;
}