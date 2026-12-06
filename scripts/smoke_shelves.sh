#!/usr/bin/env bash
# Library shelf filter: reading -> finished -> reading, against the fake site.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
PORT="${PORT:-8095}"
WORK="$HOME/at-shelves"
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

echo ">> running the shelf scenario"
HOME="$WORK/home" AT_DEBUG=1 AT_SHOTS="$WORK/shots" AT_SCENARIO="$ROOT/tests/stub/scenario-shelves.txt" \
AT_KEYBOARD_TEXTS='me@example.com|secret-pass' \
LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.lab.app" > "$WORK/app.log" 2>&1
rc=$?
[ "$rc" -eq 0 ] && echo "PASS app exit code" || { echo "FAIL app exit code ($rc)"; failures=$((failures+1)); }

LOG="$WORK/home/system/author.today/debug.log"
check "$LOG" "library\[reading\]: ok, 2 works" "reading shelf loaded"
check "$LOG" "library\[finished\]: ok, 1 works" "finished shelf loaded"
check "$WORK/server.log" "/u/ivan/library/all" "the site was asked for all works"
check "$WORK/server.log" "/u/ivan/library/finished" "the site was asked for the finished shelf"
check "$WORK/server.log" "GET /cover/" "book covers were requested"
COVERS=$(ls -1 "$WORK/home/system/author.today/covers" 2>/dev/null | wc -l)
[ "${COVERS:-0}" -ge 1 ] && echo "PASS covers cached ($COVERS files)" \
    || { echo "FAIL no cover files in the cache"; failures=$((failures+1)); }
check "$WORK/app.log" "Прочитанная книга" "the finished work is on screen"
[ "$(ls -1 "$WORK"/shots/*.png 2>/dev/null | wc -l)" -ge 4 ] && echo "PASS screenshots" \
    || { echo "FAIL screenshots"; failures=$((failures+1)); }

echo
if [ "$failures" -eq 0 ]; then echo "SHELVES SMOKE OK"; exit 0; fi
echo "SHELVES SMOKE FAILED ($failures)"
tail -20 "$WORK/app.log"
exit 1
