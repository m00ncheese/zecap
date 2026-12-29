#!/bin/bash
set -e

# Source the prepare.sh script to get environment variables and ensure image/cache setup
SCRIPT_DIR=$(dirname "$(readlink -f "$0")")
source "$SCRIPT_DIR"/prepare.sh build zecap-build

echo "Entering interactive build environment container (zecap-build:latest)..."
docker run --rm -it \
    ${RUN_ARGS[@]} \
    /bin/bash
