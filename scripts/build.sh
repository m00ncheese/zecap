#!/bin/bash
set -e

# Help message
function print_help {
    echo "Usage: $0 [OPTIONS]"
    echo "Options:"
    echo "  -t, --type TYPE      Build type: release, debug, asan, tsan (Default: release)"
    echo "  -c, --compiler NAME  Compiler: gcc, clang, clang-libcxx (Default: gcc)"
    echo "  --no-tests           Compile code but skip running the test suite"
    echo "  -h, --help           Print this help message"
}

# Default parameters
BUILD_TYPE="release"
COMPILER="gcc"
RUN_TESTS=true

# Parse command line arguments
while [[ $# -gt 0 ]]; do
    case $1 in
    -t | --type)
        BUILD_TYPE="$2"
        shift 2
        ;;
    -c | --compiler)
        COMPILER="$2"
        shift 2
        ;;
    --no-tests)
        RUN_TESTS=false
        shift
        ;;
    -h | --help)
        print_help
        exit 0
        ;;
    *)
        echo "Unknown option: $1"
        print_help
        exit 1
        ;;
    esac
done

SCRIPT_DIR=$(dirname "$(readlink -f "$0")")
source "$SCRIPT_DIR/prepare.sh" build zecap-build:latest

echo "=== Executing $COMPILER-$BUILD_TYPE build inside bare container ==="

if [ "$RUN_TESTS" = "true" ]; then
    TEST_CMD="${CONTAINER_WORKSPACE}/scripts/build/run_tests.sh $BUILD_TYPE $COMPILER"
else
    TEST_CMD="echo 'Skipping tests as per user request.'"
fi

# TSan must disable ASLR on kernels with high ASLR entropy (vm.mmap_rnd_bits=32, as on this host),
# or it fails at random with "incompatible memory layout". It does so through personality(),
# which Docker's default seccomp profile blocks. So tsan runs, and only they, go without seccomp.
SECURITY_ARGS=()
if [ "$BUILD_TYPE" = "tsan" ]; then
    SECURITY_ARGS=(--security-opt seccomp=unconfined)
fi

# Execute the complete pipeline inside a one-time container instance.
# Any failing step (including tests) fails the whole script.
docker run --rm \
    "${SECURITY_ARGS[@]}" \
    ${RUN_ARGS[@]} \
    /bin/bash -c "
        set -e
        ${CONTAINER_WORKSPACE}/scripts/build/run_conan.sh $BUILD_TYPE $COMPILER
        ${CONTAINER_WORKSPACE}/scripts/build/run_cmake.sh $BUILD_TYPE $COMPILER
        $TEST_CMD
    "
