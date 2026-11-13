#!/usr/bin/env bash
# Builds tools/tls_probe.cpp with the same link flags as the portable app and runs
# it under qemu, so CA handling matches what happens on the reader.
set -euo pipefail
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
OUT="$HOME/tls_probe"

PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    arm-obreey-linux-gnueabi-g++ -std=c++14 -O1 -fsigned-char \
    -march=armv7-a -mfpu=neon -mfloat-abi=softfp \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/include" \
    "$ROOT/tools/tls_probe.cpp" -o "$OUT" \
    -Wl,-Bstatic "$SYSROOT/libcurl-openssl/usr/lib/libcurl.a" -lcares -lz \
    -Wl,-Bdynamic -lssl -lcrypto -lpthread -ldl

LD_LIBRARY_PATH="$SYSROOT/usr/lib" "$QEMU" -L "$SYSROOT" "$OUT"
