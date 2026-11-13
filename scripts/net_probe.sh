#!/usr/bin/env bash
# Runs the ARM libcurl probe under qemu-arm to see the real TLS/DNS error text.
set -euo pipefail
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
OUT="$(mktemp -d)/net_probe"

PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" arm-obreey-linux-gnueabi-g++ \
    -std=c++14 -O1 \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/include" \
    "$ROOT/tests/stub/net_probe.cpp" -o "$OUT" \
    -L"$SYSROOT/usr/lib" -lcurl
LD_LIBRARY_PATH="$SYSROOT/usr/lib" "$QEMU" -L "$SYSROOT" "$OUT"
