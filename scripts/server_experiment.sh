#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${PROJECT_ROOT}"

mkdir -p results/raw

# 2^24 (input cardinality)
N=16777216

REPEATS=3

# dionysos has 32 logical cpus
THREADS=(1 2 4 8 16 32)

# hash bit counts
BITS=(0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18)

ALGOS=("independent" "concurrent")

# 0 = normal OS scheduling, 1 = pin worker thread x to logical cpu x
PIN_VALUES=(0 1)

TIMESTAMP="$(date +%Y%m%d_%H%M%S)"
HOST="$(hostname)"
OUTFILE="results/raw/server_experiment_${HOST}_${TIMESTAMP}.csv"

make

echo "host,repeat,algo,threads,bits,n_tuples,pin,repeats,seconds,mtuples_per_sec" > "${OUTFILE}"

for algo in "${ALGOS[@]}"; do
    for pin in "${PIN_VALUES[@]}"; do
        for threads in "${THREADS[@]}"; do 
            for bits in "${BITS[@]}"; do
                for repeat in $(seq 1 "${REPEATS}"); do
                    echo "Running: algo=${algo}, pin=${pin}, threads=${threads}, bits=${bits}, repeat=${repeat}/${REPEATS}"
                    
                    RES_LINE="$(
                        ./partition_bench \
                            --algo "${algo}" \
                            --threads "${threads}" \
                            --bits "${bits}" \
                            --n "${N}" \
                            --pin "${pin}" \
                            --repeats "${REPEATS}" \
                            | tail -n 1 
                    )"
                    
                    echo "${HOST}, ${repeat}, ${RES_LINE}" >> "${OUTFILE}"
                done
            done 
        done 
    done 
done

echo "Experiment finished. Results written to: ${OUTFILE}"