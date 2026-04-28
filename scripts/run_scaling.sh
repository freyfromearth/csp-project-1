#!/usr/bin/env bash

# exit if any command fails
set -euo pipefail

# move to project root directory
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${PROJECT_ROOT}"

####### Experiment parameters #######

# number of tuples per run
N=100000

# the benchmark program accepts the REPEATS arg even though the current
# implementation doesn't average internally yet
REPEATS=3

# thread counts to sweep
THREADS=(1 2 4 8)

# hash-bit counts to sweep
BITS=(0 2 4 6 8)

# chosen algorithms 
ALGOS=("independent" "concurrent")
####### ####### ####### #######  

# output CSV path for this batch of runs
OUTFILE="results/raw/scaling_local.csv"

# make sure output dir exists
mkdir -p results/raw

# CSV header
echo "algo,threads,bits,n_tuples,pin,repeats,seconds,mtuples_per_sec" > "${OUTFILE}"

# build project
make

# for every combination of algorithm, thread count, and hash bits we run the benchmark once
# and append the final CSV result line to OUTFILE
for algo in "${ALGOS[@]}"; do
    for threads in "${THREADS[@]}"; do 
        for bits in "${BITS[@]}"; do
            echo "Running: algo=${algo}, threads=${threads}, bits=${bits}, n=${N}"
            
            # run benchmark
            ./partition_bench \
            --algo "${algo}" \
            --threads "${threads}" \
            --bits "${bits}" \
            --n "${N}" \
            --pin 0 \
            --repeats "${REPEATS}" \
            | tail -n 1 >> "${OUTFILE}"
        done 
    done 
done

# exit message
echo
echo "Finished local scaling sweep :)"
echo "Results written to: ${OUTFILE}"