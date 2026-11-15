#!/usr/bin/env bash
# Builds and runs the host probe: real author.today HTTP flow, no device needed.
#
# Needs libcurl headers. Without root they can be fetched as a .deb:
#   mkdir -p ~/curldev && cd ~/curldev && apt-get download libcurl4-openssl-dev
#   dpkg-deb -x libcurl4-openssl-dev_*.deb root
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CURLROOT="${CURLROOT:-$HOME/curldev/root}"
ARCHINC="$CURLROOT/usr/include/x86_64-linux-gnu"
if [ ! -f "$ARCHINC/curl/curl.h" ]; then
    echo "curl headers not found in $ARCHINC - see the header of this script" >&2
    exit 1
fi

OUT="$(mktemp -d)/host_probe"
g++ -std=c++14 -O1 -g -Wall -Wextra -Wno-unused-parameter \
    -I"$ROOT/app/src" -I"$ARCHINC" \
    "$ROOT/tests/host_probe.cpp" \
    "$ROOT/app/src/ata.cpp" "$ROOT/app/src/http.cpp" \
    "$ROOT/app/src/util.cpp" "$ROOT/app/src/config.cpp" "$ROOT/app/src/reader.cpp" \
    -o "$OUT" -l:libcurl.so.4
"$OUT"
