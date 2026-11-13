#!/usr/bin/env bash
# Verifies that the built .app can actually be loaded by the firmware:
#   * every NEEDED library exists in the SDK sysroot (same libs the firmware has)
#   * every imported function is exported by one of those libraries
#   * the required glibc/libstdc++ symbol versions are not newer than the sysroot's
#
# This catches the classic "compiled fine, dies on device with 'symbol not found'".
set -euo pipefail
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APP="${1:-$ROOT/build/author.today.app}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"

[ -f "$APP" ] || { echo "no app at $APP - run scripts/build.sh first" >&2; exit 1; }

echo "app: $APP"
fail=0

echo
echo "-- NEEDED libraries --"
needed=$(readelf -d "$APP" | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p')
for lib in $needed; do
    path=$(find "$SYSROOT" -name "$lib" -print -quit 2>/dev/null || true)
    if [ -n "$path" ]; then
        echo "  ok      $lib"
    else
        echo "  MISSING $lib"
        fail=1
    fi
done

libs=()
while IFS= read -r lib; do
    p=$(find "$SYSROOT" -name "$lib" -print -quit 2>/dev/null || true)
    [ -n "$p" ] && libs+=("$p")
done <<< "$needed"

echo
echo "-- imported symbols --"
undefined=$(nm -D --undefined-only "$APP" | awk '$1 ~ /^[U]$/ {print $2}' | sed 's/@.*//' | sort -u)
defined=$(for f in "${libs[@]}"; do nm -D --defined-only "$f" 2>/dev/null || true; done |
          awk '{print $NF}' | sed 's/@.*//' | sort -u)
missing=$(comm -23 <(echo "$undefined") <(echo "$defined") || true)

total=$(echo "$undefined" | grep -c . || true)
if [ -n "$missing" ]; then
    echo "  $total imported, $(echo "$missing" | grep -c .) NOT FOUND:"
    echo "$missing" | sed 's/^/    /'
    fail=1
else
    echo "  $total imported, all resolved by the firmware libraries"
fi

echo
echo "-- symbol versions --"
appc=$(readelf -V "$APP" | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -1 || true)
appx=$(readelf -V "$APP" | grep -oE 'GLIBCXX_[0-9.]+' | sort -uV | tail -1 || true)
libc=$(find "$SYSROOT" -name 'libc.so.6' -print -quit)
libstd=$(find "$SYSROOT" -name 'libstdc++.so.6' -print -quit)
sysc=$(readelf -V "$libc" | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -1 || true)
sysx=$(readelf -V "$libstd" | grep -oE 'GLIBCXX_[0-9.]+' | sort -uV | tail -1 || true)
echo "  app needs ${appc:-?} / ${appx:-?}"
echo "  sysroot has ${sysc:-?} / ${sysx:-?}"
if [ "${appx:-0}" \> "${sysx:-0}" ] || [ "${appc:-0}" \> "${sysc:-0}" ]; then
    echo "  FAIL: app needs newer symbols than the firmware provides"
    fail=1
fi

echo
if [ "$fail" -eq 0 ]; then
    echo "ABI CHECK OK"
else
    echo "ABI CHECK FAILED"
fi
exit "$fail"
