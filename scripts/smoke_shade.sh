#!/usr/bin/env bash
# System panel ("shade") gesture: swipe down from the top edge on any screen.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
WORK="$HOME/at-shade"
failures=0

check() { if grep -aq -- "$2" "$1"; then echo "PASS $3"; else echo "FAIL $3 (pattern: $2)"; failures=$((failures+1)); fi; }

rm -rf "$WORK"
mkdir -p "$WORK/home" "$WORK/shots"

echo ">> building test build"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    BASE_URL="http://127.0.0.1:8094" bash "$ROOT/scripts/build.sh" > /dev/null

echo ">> building stub libinkview"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    arm-obreey-linux-gnueabi-g++ -std=c++14 -O1 -g -shared -fPIC \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
    "$ROOT/tests/stub/inkview_stub.cpp" -o "$WORK/libinkview.so"

echo ">> running the shade scenario"
HOME="$WORK/home" AT_DEBUG=1 AT_SHOTS="$WORK/shots" AT_SCENARIO="$ROOT/tests/stub/scenario-shade.txt" \
LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.lab.app" > "$WORK/app.log" 2>&1
rc=$?
[ "$rc" -eq 0 ] && echo "PASS app exit code" || { echo "FAIL app exit code ($rc)"; failures=$((failures+1)); }

LOG="$WORK/home/system/author.today/debug.log"
OPENED=$(grep -ac 'system panel: opened from the status bar' "$LOG" || true)
[ "${OPENED:-0}" -ge 2 ] && echo "PASS panel opened from the status bar ($OPENED times)" \
    || { echo "FAIL panel not opened from the status bar"; failures=$((failures+1)); }
STUB_OPENS=$(grep -ac 'OpenControlPanel' "$WORK/app.log" || true)
[ "${STUB_OPENS:-0}" -ge 2 ] && echo "PASS OpenControlPanel called ($STUB_OPENS)" \
    || { echo "FAIL OpenControlPanel not called"; failures=$((failures+1)); }
# A tap on the inert part of the strip must not trigger anything: it maps to a different
# action than the shade arrow, and no panel is opened for it.
ARROW_ACTION=$(grep -a 'touch 1200,32 ->' "$LOG" | head -1 | sed 's/.*-> //')
BAR_ACTION=$(grep -a 'touch 600,32 ->' "$LOG" | head -1 | sed 's/.*-> //')
if [ -n "${ARROW_ACTION:-}" ] && [ -n "${BAR_ACTION:-}" ] && [ "$ARROW_ACTION" != "$BAR_ACTION" ]; then
    echo "PASS inert strip tap does nothing (arrow=$ARROW_ACTION, bar=$BAR_ACTION)"
else
    echo "FAIL inert strip tap was not the no-op action"; failures=$((failures+1))
fi
# The clock is drawn in the strip (HH:MM at x=40, y=0).
if grep -aqE 'text 40,0,[0-9]+,[0-9]+: [0-9]{2}:[0-9]{2}' "$WORK/app.log"; then
    echo "PASS clock is drawn in the status strip"
else
    echo "FAIL clock is not in the status strip"; failures=$((failures+1))
fi
# ... while normal taps below it still work (the library screen opened).
check "$LOG" "touch 600,855" "normal taps still work"

echo
if [ "$failures" -eq 0 ]; then echo "SHADE SMOKE OK"; exit 0; fi
echo "SHADE SMOKE FAILED ($failures)"
tail -20 "$WORK/app.log"
exit 1
