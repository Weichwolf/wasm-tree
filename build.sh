#!/usr/bin/env bash
# Konfiguriert (falls noetig) und baut das Projekt nach build/.
set -euo pipefail
cd "$(dirname "$0")"

# Emscripten-Umgebung laden (passe den Pfad an, falls emsdk woanders liegt).
source ~/Git/emsdk/emsdk_env.sh >/dev/null 2>&1

if [ ! -d build ]; then
    emcmake cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
fi
cmake --build build

echo
echo "Fertig: build/index.html"
echo "Starten mit: ./serve.sh"
