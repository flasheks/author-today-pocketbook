#!/usr/bin/env bash
# Online reader smoke test in the simulator against the local fake site:
#   login -> library -> work with downloads disabled -> built-in reader ->
#   page turns -> chapter list -> another chapter.
#
# Needs the same one-time setup as scripts/run_stub.sh (qemu-user-static).
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
PORT="${PORT:-8098}"
WORK="$HOME/at-reader-smoke"
APP_LOG="$WORK/app.log"
SERVER_LOG="$WORK/server.log"
STATE="$WORK/home/system/author.today"
failures=0

check() { if grep -aq -- "$2" "$1"; then echo "PASS $3"; else echo "FAIL $3 (pattern: $2)"; failures=$((failures+1)); fi; }
check_not() { if grep -aq -- "$2" "$1"; then echo "FAIL $3 (pattern: $2)"; failures=$((failures+1)); else echo "PASS $3"; fi; }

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

echo ">> running the reader scenario"
HOME="$WORK/home" AT_SHOTS="$WORK/shots" AT_SCENARIO="$ROOT/tests/stub/scenario-reader.txt" \
AT_KEYBOARD_TEXTS='me@example.com|secret-pass' \
LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.lab.app" > "$APP_LOG" 2>&1
rc=$?
[ "$rc" -eq 0 ] && echo "PASS app exit code" || { echo "FAIL app exit code ($rc)"; failures=$((failures+1)); }

echo
echo "== protocol (fake server log) =="
check "$SERVER_LOG" "POST /account/login" "login POST reached the server"
check "$SERVER_LOG" "/home/library" "library page requested"
check "$SERVER_LOG" "GET /work/download?id=2002" "download of the online-only work attempted"
check "$SERVER_LOG" "GET /work/2002" "work page asked why the download was refused"
check "$SERVER_LOG" "GET /reader/2002" "reader page requested"
check "$SERVER_LOG" "GET /reader/2002/chapter?id=3001" "first chapter fetched"
check "$SERVER_LOG" "GET /reader/2002/chapter?id=3002" "second chapter fetched from the list"
check "$SERVER_LOG" "POST /st/v1/reader/update-progress" "reading position reported to the site"

echo
echo "== app behaviour =="
LOG="$STATE/debug.log"
check "$LOG" "login ok" "login succeeded"
check "$LOG" "download: empty body" "empty download answer recognised"
check "$LOG" "download reason: allowDownloads=false" "site explained the refusal"
check "$LOG" "reader: 2002, chapters=3" "chapter list parsed"
check "$LOG" "reader progress:" "progress reported by the app"
check "$LOG" "chapter 3001:" "first chapter decoded"
check "$LOG" "chapter 3002:" "second chapter decoded"
check "$APP_LOG" "Читать здесь" "the app offered to read online"
# Justified lines are drawn word by word, so the phrase is no longer one call.
check "$APP_LOG" "проверка" "chapter text is drawn on screen"
check "$APP_LOG" "пагинации" "line is drawn word by word (justification)"
check "$APP_LOG" "стр." "page counter is in the bottom bar"
check "$APP_LOG" "SetPanelType(10)" "framebuffer offset is disabled for our canvas"
check "$LOG" "bar_y=1610" "chapter strip is laid out at the bottom"
check "$APP_LOG" "text 40,1616" "chapter strip is drawn at the bottom"
check "$APP_LOG" "Вторая глава локального двойника" "the other chapter is drawn after the tap"
check "$APP_LOG" "Настройки шрифта" "reader menu has the font settings item"
check "$LOG" "font size: 42 pt" "font stepper works from the reader"
check "$LOG" "pinch: font 63 pt" "two-finger pinch changes the font"
check "$APP_LOG" "pinch 400,800 900,800" "the stub delivered a two-finger gesture"
# Leave the reader and open the book again: the exact page must come back.
RESTORED=$(grep -ac 'стр. 3/3' "$APP_LOG" || true)
[ "${RESTORED:-0}" -ge 2 ] && echo "PASS exact page restored after reopening ($RESTORED renders)" \
    || { echo "FAIL exact page not restored (стр. 3/3 renders: ${RESTORED:-0})"; failures=$((failures+1)); }

echo
echo "== state on disk =="
if [ -s "$STATE/chapters/2002-3001.txt" ]; then
    echo "PASS chapter cached: $(wc -c < "$STATE/chapters/2002-3001.txt") bytes"
else
    echo "FAIL chapter cache missing"
    failures=$((failures+1))
fi
if awk -F'\t' 'NF>=4 && $4 ~ /^[0-9]+[.][0-9]+$/ {found=1} END{exit !found}' \
        "$STATE/reading.tsv" 2>/dev/null; then
    echo "PASS reading position saved with percent: $(grep -a '^2002' "$STATE/reading.tsv")"
else
    echo "FAIL reading position not saved (chapter + page + percent expected)"
    cat "$STATE/reading.tsv" 2>/dev/null | sed 's/^/    /'
    failures=$((failures+1))
fi
SHOTS=$(ls -1 "$WORK/shots"/*.png 2>/dev/null | wc -l)
[ "$SHOTS" -ge 9 ] && echo "PASS screenshots ($SHOTS)" \
    || { echo "FAIL screenshots ($SHOTS < 9)"; failures=$((failures+1)); }

echo
if [ "$failures" -eq 0 ]; then
    echo "READER SMOKE OK"
    exit 0
fi
echo "READER SMOKE FAILED ($failures)"
echo "--- app log tail ---"
tail -30 "$APP_LOG"
echo "--- debug.log ---"
tail -30 "$LOG" 2>/dev/null
exit 1
