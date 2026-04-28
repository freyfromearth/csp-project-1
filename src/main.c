#include <stdio.h>
#include <stdlib.h>

#include "config.h"
#include "partition.h"
#include "input.h"

static void print_usage(const char *progname) {
    fprintf(stderr, 
        "Usage: %s [--algo independent|concurrent] [--threads N] [--bits B]\n"
        "          [--n N_TUPLES] [--pin 0|1] [--repeats R] [--seed S]\n",
        progname);
}

// Parse config, allocate input, generate input, dispatch algorithm, print result
int main(int argc, char **argv) {
    bench_cfg_t cfg;
    if (parse_args(argc, argv, &cfg) != 0) {
        print_usage(argv[0]);
        return 1;
    }

    print_cfg(&cfg);

    tuple_t *input = malloc(cfg.n_tuples * sizeof(tuple_t));
    if (!input) {
        fprintf(stderr, "Failed to allocate input array\n");
        return 1;
    }
    if (gen_input(input, cfg.n_tuples, cfg.seed) != 0) {
        fprintf(stderr, "Failed to generate input\n");
        return 1;
    }

    bench_res_t res;
    int rc;

    if (cfg.algo == INDEPENDENT) {
        rc = run_independent(&cfg, input, &res);
    } else {
        rc = run_concurrent(&cfg, input, &res);
    }

    if (rc != 0) {
        fprintf(stderr, "Benchmark failed\n");
        free(input);
        return 1;
    }

    printf("\n");
    printf("algo,threads,bits,n_tuples,pin,repeats,secs,mtuples_per_sec\n");
    printf("%s,%d,%d,%zu,%d,%d,%.6f,%.3f\n",
            algo_to_string(cfg.algo),
            cfg.threads,
            cfg.bits,
            cfg.n_tuples,
            cfg.pin_threads,
            cfg.repeats,
            res.secs,
            res.mtuples_per_sec);
    
    free(input);
    return 0;
}