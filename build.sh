#!/usr/bin/env bash
# Build build/SMS.app in the firmware's toolchain container.
set -euo pipefail
cd "$(dirname "$0")"
IMAGE=uvk1-uvk5v3
command -v docker >/dev/null || { echo "docker not found"; exit 1; }
[ -n "$(docker images -q "$IMAGE")" ] || docker build -t "$IMAGE" - < Dockerfile
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/work -w /work "$IMAGE" bash ./build-app.sh
mkdir -p build
mv -f SMS.app build/
echo "build/SMS.app"
