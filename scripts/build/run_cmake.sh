#!/bin/bash
set -e
BUILD_TYPE=${1:-release}
COMPILER=${2:-gcc}

echo "=== CMake configure & build for ${COMPILER}-${BUILD_TYPE} ==="
cmake --preset ${COMPILER}-${BUILD_TYPE}
cmake --build --preset ${COMPILER}-${BUILD_TYPE}
