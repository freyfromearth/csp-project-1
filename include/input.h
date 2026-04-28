#ifndef INPUT_H
#define INPUT_H

#include <stddef.h>
#include <stdint.h>
#include "partition.h"

int gen_input(tuple_t *input, size_t n, uint64_t seed);

#endif