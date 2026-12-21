#!/usr/bin/env bash
# Over-the-air update smoke test in the simulator:
#   manifest (version 1.3) -> dialog -> download -> SHA-256 + signature -> replace the app;
#   the second start on the same day does not check again;
#   a tampered signature is rejected and the app stays untouched.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
PORT="${PORT:-8093}"
WORK="$HOME/at-update"
failures=0

check() { if grep -aq -- "$2" "$1"; then echo "PASS $3"; else echo "FAIL $3 (pattern: $2)"; failures=$((failures+1)); fi; }
check_not() { if grep -aq -- "$2" "$1"; then echo "FAIL $3 (pattern: $2)"; failures=$((failures+1)); else echo "PASS $3"; fi; }

rm -rf "$WORK"
mkdir -p "$WORK/home" "$WORK/home2" "$WORK/shots" "$WORK/update"

echo ">> building test build (fake site on port $PORT, test signed updates)"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    BASE_URL="http://127.0.0.1:$PORT" \
    AT_PUBKEY_HEADER="$ROOT/tests/fixtures/test-release-key.h" \
    bash "$ROOT/scripts/build.sh" > /dev/null
cp "$ROOT/build/author.today.lab.app" "$WORK/update/author.today.app"

echo ">> signing the fake update 1.4"
openssl dgst -sha256 -sign "$ROOT/tests/fixtures/test-release-private.pem" \
    -out "$WORK/update/author.today.app.sig" "$WORK/update/author.today.app"
SHA=$(sha256sum "$WORK/update/author.today.app" | cut -d' ' -f1)
SIZE=$(stat -c%s "$WORK/update/author.today.app")
cat > "$WORK/update/latest.json" <<JSON
{"version":"1.4","url":"author.today.app","sig":"author.today.app.sig",
 "sha256":"$SHA","size":$SIZE,"notes":"Тестовое обновление"}
JSON

echo ">> building stub libinkview"
PATH="$SDK/usr/bin:$PATH" LD_LIBRARY_PATH="$SDK/usr/lib" \
    arm-obreey-linux-gnueabi-g++ -std=c++14 -O1 -g -shared -fPIC \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
    "$ROOT/tests/stub/inkview_stub.cpp" -o "$WORK/libinkview.so"

start_server() { # start_server <log> [tamper]
    FAKE_UPDATE_DIR="$WORK/update" FAKE_UPDATE_TAMPER="${2:-}" \
        python3 "$ROOT/tests/stub/fake_server.py" --port "$PORT" > "$1" 2>&1 &
    SERVER_PID=$!
    for _ in $(seq 1 40); do grep -aq LISTENING "$1" && break; sleep 0.1; done
}

run_app() { # run_app <home> <scenario> <app-log>
    HOME="$1" AT_DEBUG=1 AT_SHOTS="$WORK/shots" AT_SCENARIO="$2" \
    LD_LIBRARY_PATH="$WORK:$SYSROOT/usr/lib" \
        "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.lab.app" > "$3" 2>&1
}

echo ">> run 1: update 1.4 available"
start_server "$WORK/server1.log"
run_app "$WORK/home" "$ROOT/tests/stub/scenario-update.txt" "$WORK/app1.log"
RC=$?
kill "$SERVER_PID" 2>/dev/null
[ "$RC" -eq 0 ] && echo "PASS app exit code" || { echo "FAIL app exit code ($RC)"; failures=$((failures+1)); }

check "$WORK/server1.log" "GET /update/latest.json" "manifest requested at start-up"
check "$WORK/server1.log" "GET /update/author.today.app" "binary downloaded"
check "$WORK/server1.log" "GET /update/author.today.app.sig" "signature downloaded"
check "$WORK/home/system/author.today/debug.log" "update: installed 1.4" "update installed"
check "$WORK/app1.log" "Версия 1.4 установлена" "the user is told to restart"
if cmp -s "$WORK/update/author.today.app" "$WORK/home/applications/author.today.app"; then
    echo "PASS the app binary was replaced by the update"
else
    echo "FAIL the app binary was not replaced"; failures=$((failures+1))
fi
check "$WORK/home/system/author.today/config.ini" "lastUpdateCheck=" "the check date is stored"

echo ">> run 2: same day, second start - no new check"
BEFORE=$(grep -c "latest.json" "$WORK/server1.log" || true)
start_server "$WORK/server2.log"
run_app "$WORK/home" "$ROOT/tests/stub/scenario-update-second.txt" "$WORK/app2.log"
kill "$SERVER_PID" 2>/dev/null
check_not "$WORK/server2.log" "latest.json" "no manifest request on the second start of the day"
AFTER=$(grep -c "latest.json" "$WORK/server1.log" || true)
[ "$BEFORE" = "$AFTER" ] || { echo "FAIL first server log changed"; failures=$((failures+1)); }

echo ">> run 3: tampered signature is rejected"
start_server "$WORK/server3.log" "sig"
run_app "$WORK/home2" "$ROOT/tests/stub/scenario-update.txt" "$WORK/app3.log"
RC=$?
kill "$SERVER_PID" 2>/dev/null
[ "$RC" -eq 0 ] && echo "PASS app exit code (tampered)" || { echo "FAIL app exit code (tampered) $RC"; failures=$((failures+1)); }
check "$WORK/home2/system/author.today/debug.log" "update failed: подпись неверна" "signature verified"
if [ -e "$WORK/home2/applications/author.today.app" ]; then
    echo "FAIL the app was replaced despite a bad signature"; failures=$((failures+1))
else
    echo "PASS the app was not replaced with a bad signature"
fi
check "$WORK/app3.log" "Обновление не установлено" "the user sees the failure"

echo
if [ "$failures" -eq 0 ]; then echo "UPDATE SMOKE OK"; exit 0; fi
echo "UPDATE SMOKE FAILED ($failures)"
tail -20 "$WORK/app1.log"
exit 1
