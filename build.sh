#!/bin/bash
set -e

PROJECT_DIR="$(cd "$(dirname "$0")" && pwd)"

exec podman run --rm -it --userns=keep-id \
  -v "${PROJECT_DIR}:/work:Z" \
  rg35xx-builder \
  make -C /work/buildroot O=/work/output BR2_EXTERNAL=/work/br2-external "$@"
