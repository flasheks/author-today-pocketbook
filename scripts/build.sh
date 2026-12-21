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
    DEFS+=("-DAT_UPDATE_MANIFEST_URL=\"$BASE_URL/update/latest.json\"")
    OUT="${OUT:-$OUTDIR/author.today.lab.app}"
else
    OUT="${OUT:-$OUTDIR/author.today.app}"
fi
SRC=("$ROOT"/app/src/*.cpp)

# Firmware 6.10 dropped some shared libraries that older SDKs linked against
# (see MobileRead "Help debugging application crash on 6.10 firmwares").
#   STATIC_DEPS=1  curl/cares/zlib + libstdc++/libgcc are linked in; ssl/crypto stay shared
#   PORTABLE=1     same, plus rpath /mnt/ext1/system/lib/author.today so our own
#                  libssl/libcrypto can be shipped next to the app (see scripts/prepare_libs.sh)
LINK=(-linkview)
EXTRA_CXX=()
RPATH=()
if [ "${STATIC_DEPS:-0}" = "1" ] || [ "${PORTABLE:-0}" = "1" ]; then
    # The SDK ships three static curl builds; only libcurl-openssl avoids NSPR.
    # c-ares does DNS, zlib does gzip: both are static here, so only ssl/crypto
    # remain as shared dependencies.
    LINK+=(-Wl,-Bstatic
           "$SYSROOT/libcurl-openssl/usr/lib/libcurl.a"
           -lcares -lz
           -Wl,-Bdynamic
           -lssl -lcrypto -lpthread -ldl)
    EXTRA_CXX+=(-static-libstdc++ -static-libgcc)
else
    LINK+=(-lcurl -lssl -lcrypto -lpthread -ldl -lz)
fi
if [ "${PORTABLE:-0}" = "1" ]; then
    RPATH+=(-Wl,-rpath,/mnt/ext1/system/lib/author.today
            -Wl,-rpath-link,"$SYSROOT/usr/lib")
fi

echo ">> $CXX ${#SRC[@]} files -> $OUT"
if [ -n "${AT_PUBKEY_HEADER:-}" ]; then
    DEFS+=("-DAT_PUBKEY_HEADER=\"$AT_PUBKEY_HEADER\"")
fi
echo ">> defines: -DPLATFORM_FC ${DEFS[*]:-}  STATIC_DEPS=${STATIC_DEPS:-0} PORTABLE=${PORTABLE:-0}"
"$CXX" -std=c++14 -O2 -g -DPLATFORM_FC -fsigned-char "${DEFS[@]}" "${EXTRA_CXX[@]}" \
    -Wall -Wextra -Wno-unused-parameter \
    -march=armv7-a -mtune=cortex-a8 -mfpu=neon -mfloat-abi=softfp \
    --sysroot="$SYSROOT" \
    -I"$SYSROOT/usr/local/include" -I"$SYSROOT/usr/include" \
    "${SRC[@]}" -o "$OUT" \
    -L"$SYSROOT/usr/local/lib" -L"$SYSROOT/usr/lib" \
    "${RPATH[@]}" "${LINK[@]}"

arm-obreey-linux-gnueabi-strip --strip-unneeded "$OUT" 2>/dev/null || true

echo ">> built:"
ls -l "$OUT"
file "$OUT"
readelf -d "$OUT" | grep NEEDED || true
