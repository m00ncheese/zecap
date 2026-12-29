#!/bin/bash
set -e

TARGET="$1"
IMAGE="$2"

# Sourced by build.sh, dev.sh and inspect_build.sh. Everything below works from the project root
# (the Docker build context, the presets, the Conan cache name), wherever the caller was started.
SCRIPT_DIR=$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")
PROJECT_ROOT=$(readlink -f "$SCRIPT_DIR/..")
cd "$PROJECT_ROOT"

# Always (re)build the image: Docker's layer cache makes this a no-op when the
# Dockerfile is unchanged, and it guarantees the local image never lags behind
# the Dockerfile that CI uses (e.g. an old compiler version).
#
# The output is filtered down to the steps that actually run: in the usual, fully cached case
# nothing is printed, and after a Dockerfile change the slow parts (apt, then exporting and
# unpacking the image, which loads the disk but neither CPU nor network) are visible as they happen.
echo "Ensuring Docker image $IMAGE is up to date..."
set -o pipefail
docker build --progress=plain \
    --build-arg USER_UID="$(id -u)" \
    --build-arg USER_GID="$(id -g)" \
    --target $TARGET -t $IMAGE . 2>&1 | awk '
    # Lines without a step number are errors: always print them.
    !/^#[0-9]+ / { if (NF) print; fflush(); next }
    {
        match($0, /^#[0-9]+ /)
        id = substr($0, 1, RLENGTH - 1)
        rest = substr($0, RLENGTH + 1)
    }
    id == "#0" || rest ~ /^\[internal\]/ { skip[id] = 1 }
    id in skip { next }
    rest ~ /^exporting to image/ { export_id = id }
    # Hold a step header until we know whether the step runs or comes from the cache.
    rest ~ /^\[/ || id == export_id && !(id in shown) && !(id in header) { header[id] = $0; next }
    rest ~ /^CACHED/ { delete header[id]; next }
    rest ~ /^resolve / { next }
    # Exporting a fully cached image takes no time: show it only after a step ran.
    id == export_id && !ran { next }
    rest ~ /^DONE/ && (id in header) && header[id] !~ / RUN / && id != export_id { delete header[id]; next }
    {
        if (id in header) {
            print header[id]
            if (header[id] ~ / RUN /) ran = 1
            delete header[id]
            shown[id] = 1
        }
        print
        fflush()
    }'
set +o pipefail

# Generate a unique 8-character hash from the current working directory path.
# This isolates the Conan cache for each individual 'git worktree' or project copy on the disk,
# preventing concurrent file access locks and profile corruption during parallel builds.
PWD_HASH=$(pwd | md5sum | cut -c1-8)
CONAN_DOCKER_CACHE="$HOME/.conan2_zecap_${PWD_HASH}"

RUN_FROM_USER=(
        --user "$(id -u):$(id -g)"
        -e HOME="/home/developer"
        -v "$CONAN_DOCKER_CACHE":"/home/developer/.conan2")

# Ensure host Conan cache folder exists
mkdir -p "$CONAN_DOCKER_CACHE"

CONTAINER_WORKSPACE="/workspace"
RUN_IN_WORKSPACE=(
    -v "$PROJECT_ROOT":"$CONTAINER_WORKSPACE"
    -w "$CONTAINER_WORKSPACE")

RUN_ARGS=(
    ${RUN_FROM_USER[@]}
    ${RUN_IN_WORKSPACE[@]}
    $IMAGE
    )
