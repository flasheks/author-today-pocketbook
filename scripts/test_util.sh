#!/usr/bin/env bash
# Host-side unit tests: g++ on the dev machine, no SDK, no device.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="$(mktemp -d)/test_util"
g++ -std=c++14 -O1 -g -Wall -Wextra -o "$OUT" \
    "$ROOT/tests/test_util.cpp" "$ROOT/app/src/util.cpp"
"$OUT"
