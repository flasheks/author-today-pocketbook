#!/usr/bin/env bash
# Reader menu: status change from inside the book (work/updateLibrary).
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
PORT="${PORT:-8093}"
WORK="$HOME/at-menu"
failures=0

check() { if grep -aq -- "$2" "$1"; then echo "PASS $3"; else echo "FAIL $3 (pattern: $2)"; failures=$((failures+1)); fi; }

rm -rf "$WORK"
mkdir -p "$WORK/home" "$WORK/shots"

echo ">> building test build (fake site on port $PORT)"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    BASE_URL="http://127.0.0.1:$PORT" bash "$ROOT/scripts/build.sh" > /dev/null

echo ">> building stub libinkview"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    arm-obreey-linux-gnueabi-g++ -std=c++14 -O1 -g -shared -fPIC \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
    "$ROOT/tests/stub/inkview_stub.cpp" -o "$WORK/libinkview.so"

echo ">> starting fake author.today"
python3 "$ROOT/tests/stub/fake_server.py" --port "$PORT" > "$WORK/server.log" 2>&1 &
SERVER_PID=$!
trap 'kill "$SERVER_PID" 2>/dev/null' EXIT
for _ in $(seq 1 40); do grep -aq LISTENING "$WORK/server.log" && break; sleep 0.1; done

echo ">> running the menu scenario"
HOME="$WORK/home" AT_DEBUG=1 AT_SHOTS="$WORK/shots" AT_SCENARIO="$ROOT/tests/stub/scenario-menu-status.txt" \
AT_KEYBOARD_TEXTS='me@example.com|secret-pass' \
LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.lab.app" > "$WORK/app.log" 2>&1
rc=$?
[ "$rc" -eq 0 ] && echo "PASS app exit code" || { echo "FAIL app exit code ($rc)"; failures=$((failures+1)); }

LOG="$WORK/home/system/author.today/debug.log"
check "$WORK/server.log" "STATE 2002=saved" "the site received the new status"
check "$LOG" "status: saved" "the app reports the change"
check "$WORK/app.log" "Статус изменён" "the user sees the confirmation"
check "$WORK/app.log" "сейчас:" "the status screen shows the current shelf"
[ "$(ls -1 "$WORK"/shots/*.png 2>/dev/null | wc -l)" -ge 6 ] && echo "PASS screenshots" \
    || { echo "FAIL screenshots"; failures=$((failures+1)); }

echo
if [ "$failures" -eq 0 ]; then echo "MENU STATUS SMOKE OK"; exit 0; fi
echo "MENU STATUS SMOKE FAILED ($failures)"
tail -25 "$WORK/app.log"
exit 1
