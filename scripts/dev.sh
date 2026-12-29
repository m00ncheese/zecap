#!/bin/bash
set -e

SCRIPT_DIR=$(dirname "$(readlink -f "$0")")
source "$SCRIPT_DIR/prepare.sh" dev zecap-dev:latest


# Get the unique 8-character ID of the compiled image
# and create a completely unique volume based on this image version
IMAGE_ID=$(docker images -q "$IMAGE" | cut -c1-8)
VSCODE_EXT_VOLUME="vscode_ext_${IMAGE_ID}"
docker volume create "$VSCODE_EXT_VOLUME" > /dev/null
docker run --rm \
    -v "$VSCODE_EXT_VOLUME":/vscode_ext_volume \
    "$IMAGE" \
    chown -R $(id -u):$(id -g) /vscode_ext_volume

CONTAINER_NAME="zecap-dev-container"

echo "Try to remove old development container..."
docker rm -f "$CONTAINER_NAME" 2>/dev/null

echo "Starting development container..."
    
docker create -it \
    --name $CONTAINER_NAME \
    -v "$VSCODE_EXT_VOLUME":"/home/developer/.vscode-server" \
    -v "$HOME/.gitconfig":"/home/developer/.gitconfig":ro \
    ${RUN_ARGS[@]}
# "create" only creates it; the image's CMD (sleep infinity) keeps it running after "start",
# so that exec below, and VS Code, can attach to it.
docker start "$CONTAINER_NAME" > /dev/null


echo "Entering Docker development environment..."
docker exec -it $CONTAINER_NAME /bin/bash
