#!/usr/bin/env bash
# Verifies that a prepared cookie jar (Netscape format) signs the app in without
# a password: this is the path used for VK-registered accounts.
# Runs against the local fake author.today, same harness as smoke_e2e.sh.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
PORT="${PORT:-8098}"
WORK="$HOME/at-cookie"
failures=0

check() { if grep -aq -- "$2" "$1"; then echo "PASS $3"; else echo "FAIL $3 (pattern: $2)"; failures=$((failures+1)); fi; }

rm -rf "$WORK"
mkdir -p "$WORK/home/system/author.today" "$WORK/shots"

echo ">> building test build (fake site on port $PORT)"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    BASE_URL="http://127.0.0.1:$PORT" bash "$ROOT/scripts/build.sh" > /dev/null

echo ">> building stub libinkview"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    arm-obreey-linux-gnueabi-g++ -std=c++14 -O1 -g -shared -fPIC \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
    "$ROOT/tests/stub/inkview_stub.cpp" -o "$WORK/libinkview.so"

echo ">> writing cookie jar (as scripts/import_cookies.ps1 does)"
{
    echo "# Netscape HTTP Cookie File"
    printf '127.0.0.1\tFALSE\t/\tFALSE\t0\tsession\tfake-ok\n'
} > "$WORK/home/system/author.today/cookies.txt"
cat "$WORK/home/system/author.today/cookies.txt"

echo ">> starting fake author.today"
python3 "$ROOT/tests/stub/fake_server.py" --port "$PORT" > "$WORK/server.log" 2>&1 &
SERVER_PID=$!
trap 'kill "$SERVER_PID" 2>/dev/null' EXIT
for _ in $(seq 1 40); do
    grep -aq LISTENING "$WORK/server.log" && break
    sleep 0.1
done

echo ">> running the app, only pressing 'My library'"
HOME="$WORK/home" AT_DEBUG=1 AT_SHOTS="$WORK/shots" AT_SCENARIO="$ROOT/tests/stub/scenario-cookie.txt" \
LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.lab.app" > "$WORK/app.log" 2>&1
rc=$?
[ "$rc" -eq 0 ] && echo "PASS app exit code" || { echo "FAIL app exit code ($rc)"; failures=$((failures+1)); }

LOG="$WORK/home/system/author.today/debug.log"
check "$LOG" "library\[reading\]: ok, 2 works" "cookie jar signed the app in"
check "$WORK/server.log" "GET /home/library" "library request went out"
check "$WORK/app.log" "Моя библиотека" "library screen was drawn"
shots=$(ls -1 "$WORK/shots"/*.png 2>/dev/null | wc -l)
[ "$shots" -ge 2 ] && echo "PASS screenshots ($shots)" || { echo "FAIL screenshots ($shots < 2)"; failures=$((failures+1)); }

echo
if [ "$failures" -eq 0 ]; then echo "COOKIE JAR OK"; exit 0; fi
echo "COOKIE JAR FAILED ($failures)"
tail -15 "$WORK/app.log"
exit 1
