#!/usr/bin/env bash
# Runs any .app under qemu with the stub InkView (same harness as run_stub.sh).
# Usage: bash scripts/run_stub_app.sh build/author.today.portable.app [scenario]
set -euo pipefail
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
APP="${1:?usage: run_stub_app.sh APP [scenario]}"
SCENARIO="${2:-$ROOT/tests/stub/scenario-home.txt}"
STUB="$HOME/at-stub"
WORK="$HOME/at-run"
LOG="$WORK/app.log"

if [ ! -f "$STUB/libinkview.so" ]; then
    PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
        arm-obreey-linux-gnueabi-g++ -std=c++14 -O1 -g -shared -fPIC \
        --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
        "$ROOT/tests/stub/inkview_stub.cpp" -o "$STUB/libinkview.so"
fi

rm -rf "$WORK"
mkdir -p "$WORK/home" "$WORK/shots"
HOME="$WORK/home" AT_SHOTS="$WORK/shots" AT_SCENARIO="$SCENARIO" \
AT_CA_BUNDLE="${AT_CA_BUNDLE:-}" \
LD_LIBRARY_PATH="$STUB:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$APP" > "$LOG" 2>&1
echo "exit=$?"
grep -aE 'OpenScreen|scenario finished|shot ' "$LOG" | head -10
echo "shots: $(ls -1 "$WORK/shots" | wc -l)"
