#!/usr/bin/env bash
# End-to-end run in the simulator against a local fake author.today:
#   login -> library -> download -> FB2 stored -> OpenBook called.
#
# Needs the same one-time setup as scripts/run_stub.sh (qemu-user-static).
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
PORT="${PORT:-8099}"
WORK="$HOME/at-e2e"
APP_LOG="$WORK/app.log"
SERVER_LOG="$WORK/server.log"
failures=0

check() { if grep -aq -- "$2" "$1"; then echo "PASS $3"; else echo "FAIL $3 (pattern: $2)"; failures=$((failures+1)); fi; }

rm -rf "$WORK"
mkdir -p "$WORK/home" "$WORK/shots"

echo ">> building test build pointed at http://127.0.0.1:$PORT"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    BASE_URL="http://127.0.0.1:$PORT" bash "$ROOT/scripts/build.sh" > /dev/null

echo ">> building stub libinkview"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    arm-obreey-linux-gnueabi-g++ -std=c++14 -O1 -g -shared -fPIC \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
    "$ROOT/tests/stub/inkview_stub.cpp" -o "$WORK/libinkview.so"

echo ">> starting fake author.today"
python3 "$ROOT/tests/stub/fake_server.py" --port "$PORT" > "$SERVER_LOG" 2>&1 &
SERVER_PID=$!
trap 'kill "$SERVER_PID" 2>/dev/null' EXIT
for _ in $(seq 1 40); do
    grep -aq LISTENING "$SERVER_LOG" && break
    sleep 0.1
done

echo ">> running the app"
HOME="$WORK/home" AT_DEBUG=1 AT_SHOTS="$WORK/shots" AT_SCENARIO="$ROOT/tests/stub/scenario-e2e.txt" \
AT_KEYBOARD_TEXTS='me@example.com|secret-pass' \
LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.lab.app" > "$APP_LOG" 2>&1
app_rc=$?
[ "$app_rc" -eq 0 ] && echo "PASS app exit code" || { echo "FAIL app exit code ($app_rc)"; failures=$((failures+1)); }

echo
echo "== protocol (fake server log) =="
check "$SERVER_LOG" "POST /account/login" "login POST reached the server"
check "$SERVER_LOG" "/home/library" "library page requested"
check "$SERVER_LOG" "/work/download" "download requested"
check "$SERVER_LOG" "GET /reader/2001" "the local FB2 linked to the site chapter list"
check "$SERVER_LOG" "POST /st/v1/reader/update-progress" "the local position was pushed to the site"

echo
echo "== app behaviour =="
check "$APP_LOG" "Глава 1. Начало" "the downloaded FB2 opened in the built-in reader"
check "$APP_LOG" "двойника" "the FB2 body text is drawn"
LOG="$WORK/home/system/author.today/debug.log"
check "$LOG" "login ok" "login succeeded"
check "$LOG" "library\[reading\]: ok, 2 works" "library parsed two works"
check "$LOG" "download ok" "download stored"
[ "$(ls -1 "$WORK"/shots/*.png 2>/dev/null | wc -l)" -ge 5 ] && echo "PASS screenshots" \
    || { echo "FAIL screenshots"; failures=$((failures+1)); }

echo
echo "== downloaded file =="
FB2="$(find "$WORK/home/Books/AuthorToday" -name '*.fb2' -print -quit 2>/dev/null || true)"
if [ -n "$FB2" ]; then
    echo "PASS file saved: ${FB2#$WORK/home/}"
    if head -c 200 "$FB2" | grep -aq "FictionBook"; then
        echo "PASS file is FB2 XML"
    else
        echo "FAIL file is not FB2 XML"
        failures=$((failures+1))
    fi
    SIZE=$(stat -c%s "$FB2")
    [ "$SIZE" -gt 100 ] && echo "PASS file size $SIZE bytes" \
        || { echo "FAIL file too small ($SIZE)"; failures=$((failures+1)); }
else
    echo "FAIL no fb2 file in Books/AuthorToday"
    failures=$((failures+1))
fi

echo
if [ "$failures" -eq 0 ]; then
    echo "E2E OK"
    exit 0
fi
echo "E2E FAILED ($failures)"
echo "--- app log tail ---"
tail -20 "$APP_LOG"
exit 1
