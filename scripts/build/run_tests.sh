#!/bin/bash
set -e
BUILD_TYPE=${1:-release}
COMPILER=${2:-gcc}

echo "=== Running tests for ${COMPILER}-${BUILD_TYPE} ==="
cd build/${COMPILER}-${BUILD_TYPE}
ctest --output-on-failure
