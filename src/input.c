#include "input.h"

// change to some fancy smancy hash-style mix

int gen_input(tuple_t *input, size_t n, uint64_t seed) {
    for (size_t i = 0; i < n; i++) {
        input[i].key = i ^ seed;
        input[i].payload = i;
    }
    return 0;
}