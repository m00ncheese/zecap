#!/bin/bash
set -e
BUILD_TYPE=${1:-release}
COMPILER=${2:-gcc}
# Anything after the compiler goes to the benchmark binary, e.g. --benchmark_filter=keep/.
shift $(( $# < 2 ? $# : 2 ))

echo "=== Running benchmarks for ${COMPILER}-${BUILD_TYPE} ==="
cd build/${COMPILER}-${BUILD_TYPE}
if [ ! -x ./bin/zecap_benchmarks ]; then
    echo "ERROR: bin/zecap_benchmarks not found. Add sources to ZECAP_BENCHMARK_SOURCES in CMakeLists.txt."
    exit 1
fi
./bin/zecap_benchmarks "$@"
