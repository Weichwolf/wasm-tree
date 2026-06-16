#!/usr/bin/env bash
# Serviert den Build auf 0.0.0.0:8000 (vom Windows-Host als localhost:8000 erreichbar).
set -euo pipefail
cd "$(dirname "$0")/build"
echo "Server: http://localhost:8000  (Strg+C zum Beenden)"
exec python3 -m http.server 8000 --bind 0.0.0.0
