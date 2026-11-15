#!/usr/bin/env bash
# Offline tests: file naming, download storage, paging math. No network, no device.
# Needs libcurl headers (see scripts/test_host.sh for the one-time setup).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CURLROOT="${CURLROOT:-$HOME/curldev/root}"
ARCHINC="$CURLROOT/usr/include/x86_64-linux-gnu"
if [ ! -f "$ARCHINC/curl/curl.h" ]; then
    echo "curl headers not found in $ARCHINC - see the header of scripts/test_host.sh" >&2
    exit 1
fi

OUT="$(mktemp -d)/test_offline"
g++ -std=c++14 -O1 -g -Wall -Wextra -Wno-unused-parameter \
    -I"$ROOT/app/src" -I"$ARCHINC" \
    "$ROOT/tests/test_offline.cpp" \
    "$ROOT/app/src/ata.cpp" "$ROOT/app/src/http.cpp" \
    "$ROOT/app/src/util.cpp" "$ROOT/app/src/config.cpp" "$ROOT/app/src/reader.cpp" \
    -o "$OUT" -l:libcurl.so.4
"$OUT"
