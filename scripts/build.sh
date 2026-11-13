#!/usr/bin/env bash
# Cross-compiles app/src/*.cpp into build/author.today.app for PocketBook.
#
# The SDK is expected at $SDK (default ~/pbsdk/SDK-B288) - clone it inside WSL:
#   git clone --depth 1 --branch 6.5 https://github.com/pocketbook/SDK_6.3.0 ~/pbsdk
#
# Usage:
#   bash scripts/build.sh                                  # real site
#   BASE_URL=http://127.0.0.1:8099 bash scripts/build.sh    # test build against a local fake
set -euo pipefail

SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export PATH="$SDK/usr/bin:$PATH"
export LD_LIBRARY_PATH="$SDK/usr/lib:${LD_LIBRARY_PATH:-}"

SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
CXX="arm-obreey-linux-gnueabi-g++"
OUTDIR="$ROOT/build"
mkdir -p "$OUTDIR"

DEFS=()
if [ -n "${BASE_URL:-}" ]; then
    DEFS+=("-DATA_BASE_URL=\"$BASE_URL\"")
    OUT="${OUT:-$OUTDIR/author.today.lab.app}"
else
    OUT="${OUT:-$OUTDIR/author.today.app}"
fi
SRC=("$ROOT"/app/src/*.cpp)

echo ">> $CXX ${#SRC[@]} files -> $OUT"
echo ">> defines: -DPLATFORM_FC ${DEFS[*]:-}"
"$CXX" -std=c++14 -O2 -g -DPLATFORM_FC -fsigned-char "${DEFS[@]}" \
    -Wall -Wextra -Wno-unused-parameter \
    -march=armv7-a -mtune=cortex-a8 -mfpu=neon -mfloat-abi=softfp \
    --sysroot="$SYSROOT" \
    -I"$SYSROOT/usr/local/include" -I"$SYSROOT/usr/include" \
    "${SRC[@]}" -o "$OUT" \
    -L"$SYSROOT/usr/local/lib" -L"$SYSROOT/usr/lib" \
    -linkview -lcurl -lssl -lcrypto -lpthread

arm-obreey-linux-gnueabi-strip --strip-unneeded "$OUT" 2>/dev/null || true

echo ">> built:"
ls -l "$OUT"
file "$OUT"
readelf -d "$OUT" | grep NEEDED || true
