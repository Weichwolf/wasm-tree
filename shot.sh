#!/usr/bin/env bash
# Baut das native Headless-Screenshot-Tool und rendert die Generatoren nach
# assets/shots/. Nutzt EGL surfaceless + Mesa-Software (llvmpipe).
#   ./shot.sh [generator_name] [seed]
set -euo pipefail
cd "$(dirname "$0")"

CC=${CC:-gcc}
SRC=(src/core/mesh.c src/core/registry.c src/core/generate.c src/core/grow_sim.c
     src/core/mesh_grow.c src/core/leaf_gen.c
     src/render/render.c src/platform/native_shots.c
     src/generators/*.c)

$CC -O2 -g -std=c11 -Wall -Wno-unused-function \
    -Iinclude -Isrc -Isrc/render -Isrc/core -Ithird_party \
    "${SRC[@]}" -o tree_shots -lEGL -lGLESv2 -lz -lm

export LIBGL_ALWAYS_SOFTWARE=1
mkdir -p assets/shots
./tree_shots "$@"
