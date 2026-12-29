#!/bin/bash
set -e
BUILD_TYPE=${1:-release}
COMPILER=${2:-gcc}
PROFILE=conan/profiles/${COMPILER}

case "$BUILD_TYPE" in
    "release") CONAN_TYPE="Release"; SAN_FLAGS="" ;;
    "debug")   CONAN_TYPE="Debug";   SAN_FLAGS="" ;;
    "asan")    CONAN_TYPE="Debug";   SAN_FLAGS="'-fsanitize=address', '-fsanitize=undefined', '-fno-omit-frame-pointer'" ;;
    "tsan")    CONAN_TYPE="Debug";   SAN_FLAGS="'-fsanitize=thread'" ;;
    *) echo "Unknown build type: ${BUILD_TYPE}"; exit 1 ;;
esac

if [ ! -f "$PROFILE" ]; then
    echo "Unknown compiler: ${COMPILER} (no profile ${PROFILE})"; exit 1
fi

echo "=== Conan install for ${COMPILER}-${BUILD_TYPE} ==="
conan install . \
    --output-folder=build/${COMPILER}-${BUILD_TYPE} \
    -s build_type=${CONAN_TYPE} \
    -pr:h=${PROFILE} \
    -pr:b=${PROFILE} \
    ${SAN_FLAGS:+-c tools.build:cxxflags="[$SAN_FLAGS]"} \
    ${SAN_FLAGS:+-c tools.build:cflags="[$SAN_FLAGS]"} \
    -c tools.info.package_id:confs="['tools.build:cxxflags']" \
    --build=missing
