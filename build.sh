#!/usr/bin/env bash
set -e
docker run --rm -v "$PWD:/work" -w /work \
  -e PATH="/opt/devkitpro/devkitARM/bin:/opt/devkitpro/tools/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin" \
  devkitpro/devkitarm:latest make "$@"
