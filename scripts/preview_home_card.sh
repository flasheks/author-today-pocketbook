#!/usr/bin/env bash
# Preview the home screen with the continue card in the simulator (no device needed).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
WORK="$HOME/at-preview"

rm -rf "$WORK"
mkdir -p "$WORK/home/system/author.today" "$WORK/shots"
cp "$ROOT/tests/stub/library.tsv" "$WORK/home/system/author.today/library.tsv"
# a reading position: work 1000001, chapter 0, page 3, 12%, 25 pages, book 4.5%
now=$(date +%s)
printf '1000001\t0\t3\t12.00\t25\t%s\t0\t12\t4.50\tГлава 1\tПроверочная книга\tИван Читатель\n' "$now" \
    > "$WORK/home/system/author.today/reading.tsv"

PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    arm-obreey-linux-gnueabi-g++ -std=c++14 -O1 -g -shared -fPIC \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
    "$ROOT/tests/stub/inkview_stub.cpp" -o "$WORK/libinkview.so" > /dev/null

PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" bash "$ROOT/scripts/build.sh" > /dev/null

HOME="$WORK/home" AT_SHOTS="$WORK/shots" AT_SCENARIO="$ROOT/tests/stub/scenario-home-only.txt" \
LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.lab.app" > "$WORK/app.log" 2>&1
echo "shot:"; ls "$WORK/shots"
cp "$WORK/shots"/*.png "$ROOT/build/home-card-preview.png" 2>/dev/null || true
