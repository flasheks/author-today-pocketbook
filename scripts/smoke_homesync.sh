#!/usr/bin/env bash
# Home card follows the site: the device last read work 2002 at chapter 1, the site
# points to chapter 2 (read on another device) -> after opening the app the card must
# show that work with the site's position.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
PORT="${PORT:-8094}"
WORK="$HOME/at-homesync"
failures=0

check() { if grep -aq -- "$2" "$1"; then echo "PASS $3"; else echo "FAIL $3 (pattern: $2)"; failures=$((failures+1)); fi; }

rm -rf "$WORK"
mkdir -p "$WORK/home/system/author.today" "$WORK/shots"

# What this device remembers: work 2002 at chapter 1 of 3, page 0, 0% (old timestamp).
now=$(date +%s)
printf '2002\t3001\t0\t0.00\t1\t%s\t0\t3\t0.00\tГлава 1\tТолько онлайн\tИван Читатель\n' "$((now - 86400))" \
    > "$WORK/home/system/author.today/reading.tsv"

echo ">> building test build (fake site on port $PORT)"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    BASE_URL="http://127.0.0.1:$PORT" bash "$ROOT/scripts/build.sh" > /dev/null

echo ">> building stub libinkview"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    arm-obreey-linux-gnueabi-g++ -std=c++14 -O1 -g -shared -fPIC \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
    "$ROOT/tests/stub/inkview_stub.cpp" -o "$WORK/libinkview.so"

echo ">> starting fake author.today (site position: chapter 2 of 3, 30%)"
FAKE_START_CHAPTER=1 FAKE_START_PROGRESS=30 \
    python3 "$ROOT/tests/stub/fake_server.py" --port "$PORT" > "$WORK/server.log" 2>&1 &
SERVER_PID=$!
trap 'kill "$SERVER_PID" 2>/dev/null' EXIT
for _ in $(seq 1 40); do
    grep -aq LISTENING "$WORK/server.log" && break
    sleep 0.1
done

echo ">> running the home sync scenario"
HOME="$WORK/home" AT_DEBUG=1 AT_SHOTS="$WORK/shots" \
AT_SCENARIO="$ROOT/tests/stub/scenario-homesync.txt" \
AT_KEYBOARD_TEXTS='me@example.com|secret-pass' \
LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.lab.app" > "$WORK/app.log" 2>&1
rc=$?
[ "$rc" -eq 0 ] && echo "PASS app exit code" || { echo "FAIL app exit code ($rc)"; failures=$((failures+1)); }

LOG="$WORK/home/system/author.today/debug.log"
check "$LOG" "home sync: #2001 ahead on the site" "home sync noticed the site is ahead"
check "$WORK/app.log" "глава 2 из 3" "the home card shows the site's chapter"
check "$WORK/app.log" "Наследник уровня ХI" "the home card switched to the site book"
check "$WORK/app.log" "Только онлайн" "the local card was shown before the sync"
check "$WORK/server.log" "GET /reader/2001" "the site was asked for the work position"

echo
if [ "$failures" -eq 0 ]; then echo "HOME SYNC SMOKE OK"; exit 0; fi
echo "HOME SYNC SMOKE FAILED ($failures)"
tail -25 "$WORK/app.log"
exit 1
