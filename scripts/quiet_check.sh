#!/usr/bin/env bash
# Release check: run the app WITHOUT AT_DEBUG and show that the log stays quiet.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
WORK="$HOME/at-quiet"

rm -rf "$WORK"
mkdir -p "$WORK/shots" "$WORK/home"

echo ">> building stub"
LD_LIBRARY_PATH="$SDK/usr/lib" "$SDK/usr/bin/arm-obreey-linux-gnueabi-g++" \
    -std=c++14 -O1 -g -shared -fPIC --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
    "$ROOT/tests/stub/inkview_stub.cpp" -o "$WORK/libinkview.so" || exit 1

echo ">> building non-portable test build"
PATH="$SDK/usr/bin:$PATH" bash "$ROOT/scripts/build.sh" > "$WORK/build.log" 2>&1 || {
    echo "build failed"; tail -5 "$WORK/build.log"; exit 1; }

echo ">> running without AT_DEBUG"
HOME="$WORK/home" AT_SHOTS="$WORK/shots" AT_SCENARIO="$ROOT/tests/stub/scenario-home.txt" \
LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.app" > "$WORK/app.log" 2>&1
echo "app exit=$?"

echo "--- debug.log ---"
cat "$WORK/home/system/author.today/debug.log" 2>/dev/null
echo "--- lines: $(wc -l < "$WORK/home/system/author.today/debug.log" 2>/dev/null || echo 0)"
echo "--- stub log tail ---"
tail -3 "$WORK/app.log"
