#!/usr/bin/env bash
# Cross-device position: the site says another device read chapter 3 of a work we
# have locally at chapter 1 -> the app must ask and, on consent, jump there.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
PORT="${PORT:-8096}"
WORK="$HOME/at-jump"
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

run_app() { # run_app <scenario> <app-log>
    HOME="$WORK/home" AT_DEBUG=1 AT_SHOTS="$WORK/shots" AT_SCENARIO="$1" \
    AT_KEYBOARD_TEXTS='me@example.com|secret-pass' \
    LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
        "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.lab.app" > "$2" 2>&1
}

start_server() { # start_server <chapter-index> <progress>
    FAKE_START_CHAPTER="$1" FAKE_START_PROGRESS="$2" \
        python3 "$ROOT/tests/stub/fake_server.py" --port "$PORT" > "$WORK/server.log" 2>&1 &
    SERVER_PID=$!
    for _ in $(seq 1 40); do grep -aq LISTENING "$WORK/server.log" && break; sleep 0.1; done
}

echo ">> run 1: read here (site position chapter 1, 0%)"
start_server 0 0
run_app "$ROOT/tests/stub/scenario-jump-1.txt" "$WORK/app1.log"
kill "$SERVER_PID" 2>/dev/null
wait "$SERVER_PID" 2>/dev/null
check "$WORK/app1.log" "гл. 1/3" "the first run starts at chapter 1"

echo ">> run 2: the site now points to chapter 3, 50%"
start_server 2 50
run_app "$ROOT/tests/stub/scenario-jump-2.txt" "$WORK/app2.log"
kill "$SERVER_PID" 2>/dev/null
LOG="$WORK/home/system/author.today/debug.log"
check "$WORK/app2.log" "Вы читали на другом устройстве" "the app asks before jumping"
check "$LOG" "jumped to the position from another device" "the jump happened"
check "$WORK/app2.log" "гл. 3/3" "the reader now shows chapter 3"
[ "$(ls -1 "$WORK"/shots/*.png 2>/dev/null | wc -l)" -ge 8 ] && echo "PASS screenshots" \
    || { echo "FAIL screenshots"; failures=$((failures+1)); }

echo
if [ "$failures" -eq 0 ]; then echo "JUMP SMOKE OK"; exit 0; fi
echo "JUMP SMOKE FAILED ($failures)"
tail -25 "$WORK/app2.log"
exit 1
