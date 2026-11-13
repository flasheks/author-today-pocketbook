#!/usr/bin/env bash
# Builds two launch probes for the reader:
#   build/launch_probe.app  - libc only, writes /mnt/ext1/system/launch_probe.log
#   build/ink_probe.app     - links libinkview, draws one line, logs every event
#
# bash scripts/build_probe.sh
set -euo pipefail
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export PATH="$SDK/usr/bin:$PATH"
export LD_LIBRARY_PATH="$SDK/usr/lib:${LD_LIBRARY_PATH:-}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
CXX="arm-obreey-linux-gnueabi-g++"
mkdir -p "$ROOT/build"

COMMON=(-std=c++14 -O2 -DPLATFORM_FC -fsigned-char
        -march=armv7-a -mtune=cortex-a8 -mfpu=neon -mfloat-abi=softfp
        --sysroot="$SYSROOT"
        -I"$SYSROOT/usr/local/include" -I"$SYSROOT/usr/include")

echo ">> libc-only probe"
"$CXX" "${COMMON[@]}" "$ROOT/tools/launch_probe.cpp" -o "$ROOT/build/launch_probe.app"

echo ">> InkView probe"
"$CXX" "${COMMON[@]}" "$ROOT/tools/ink_probe.cpp" -o "$ROOT/build/ink_probe.app" \
    -L"$SYSROOT/usr/local/lib" -L"$SYSROOT/usr/lib" -linkview

echo ">> InkView probe, pure C (no libstdc++)"
arm-obreey-linux-gnueabi-gcc -std=c99 -O2 -DPLATFORM_FC \
    -march=armv7-a -mtune=cortex-a8 -mfpu=neon -mfloat-abi=softfp \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
    "$ROOT/tools/ink_probe_c.c" -o "$ROOT/build/ink_probe_c.app" \
    -L"$SYSROOT/usr/local/lib" -L"$SYSROOT/usr/lib" \
    -linkview -static-libgcc

arm-obreey-linux-gnueabi-strip --strip-unneeded "$ROOT/build/launch_probe.app" 2>/dev/null || true
arm-obreey-linux-gnueabi-strip --strip-unneeded "$ROOT/build/ink_probe.app" 2>/dev/null || true
arm-obreey-linux-gnueabi-strip --strip-unneeded "$ROOT/build/ink_probe_c.app" 2>/dev/null || true
ls -l "$ROOT/build/launch_probe.app" "$ROOT/build/ink_probe.app" "$ROOT/build/ink_probe_c.app"
file "$ROOT/build/launch_probe.app" "$ROOT/build/ink_probe.app" "$ROOT/build/ink_probe_c.app"
