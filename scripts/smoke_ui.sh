#!/usr/bin/env bash
# UI smoke test without a device: runs the real ARM binary under qemu with the stub
# InkView, then asserts on the stub log (drawn texts, stub calls) and screenshot count.
#
# One-time setup: see the header of scripts/run_stub.sh (qemu-user-static).
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LOG1="$HOME/smoke-home.log"
LOG2="$HOME/smoke-library.log"
failures=0

check() { # check <file> <pattern> <description>
    if grep -aq -- "$2" "$1"; then
        echo "PASS $3"
    else
        echo "FAIL $3 (pattern: $2)"
        failures=$((failures + 1))
    fi
}

echo "== scenario: home / login / settings / diagnostics =="
bash "$ROOT/scripts/run_stub.sh" "$ROOT/tests/stub/scenario-home.txt" > "$LOG1" 2>&1
rc=$?
[ "$rc" -eq 0 ] && echo "PASS stub run exit code" || { echo "FAIL stub run exit code ($rc)"; failures=$((failures+1)); }
check "$LOG1" "OpenScreen 1264x1680" "InkView started with Era geometry"
check "$LOG1" "Моя библиотека" "home buttons drawn"
check "$LOG1" "Вход в author.today" "library without session opens login"
check "$LOG1" "message(3,4000) Вход" "empty login shows a warning"
check "$LOG1" "46 pt" "reader font stepper works"
check "$LOG1" "Межстрочный интервал" "line spacing control is drawn"
if grep -aq "Непроверенный сертификат" "$LOG1"; then echo "FAIL insecure TLS switch still on screen"; failures=$((failures+1)); else echo "PASS no insecure TLS switch on screen"; fi
check "$LOG1" "Шрифт: NotoSerif" "system font selector applies a family"
check "$LOG1" "OpenFontSelector(Шрифт чтения, , 0)" "font dialog is opened with an empty default name, not null"
shots=$(ls -1 "$HOME/at-shots"/*.png 2>/dev/null | wc -l)
[ "$shots" -ge 8 ] && echo "PASS screenshots ($shots)" || { echo "FAIL screenshots ($shots < 8)"; failures=$((failures+1)); }

echo
echo "== scenario: seeded library, paging, opening a book =="
AT_SEED=1 bash "$ROOT/scripts/run_stub.sh" "$ROOT/tests/stub/scenario-library.txt" > "$LOG2" 2>&1
rc=$?
[ "$rc" -eq 0 ] && echo "PASS stub run exit code" || { echo "FAIL stub run exit code ($rc)"; failures=$((failures+1)); }
check "$LOG2" "Моя библиотека" "library header drawn"
check "$LOG2" "1/2" "pagination shows page 1 of 2"
check "$LOG2" "скачано" "downloaded work is marked in the list"
check "$LOG2" "Следующая" "paging buttons are drawn without arrow glyphs"
if grep -aq "◀\|▶\|✓" "$LOG2"; then echo "FAIL unsupported glyphs reached the screen"; failures=$((failures+1)); else echo "PASS no unsupported glyphs in buttons"; fi
check "$LOG2" "OpenBook(" "tapping a downloaded work opens the reader"
if grep -aq "download start" "$LOG2"; then
    echo "FAIL downloaded work must not be re-downloaded"
    failures=$((failures + 1))
else
    echo "PASS downloaded work is not re-downloaded"
fi

echo
echo "== scenario: download attempt (real HTTPS to author.today) =="
LOG3="$HOME/smoke-download.log"
AT_SEED=1 bash "$ROOT/scripts/run_stub.sh" "$ROOT/tests/stub/scenario-download.txt" > "$LOG3" 2>&1
rc=$?
[ "$rc" -eq 0 ] && echo "PASS stub run exit code" || { echo "FAIL stub run exit code ($rc)"; failures=$((failures+1)); }
check "$LOG3" "Скачивание |" "download attempt reported"
check "$LOG3" "Сайт требует повторный вход" "anonymous download is recognised as an HTML page"
if grep -aq "код 7" "$LOG3"; then
    echo "FAIL TLS failure in the sandbox (curl error code present)"
    failures=$((failures + 1))
else
    echo "PASS TLS handshake worked (no curl error code)"
fi

echo
echo "== scenario: rotation to landscape =="
LOG4="$HOME/smoke-landscape.log"
bash "$ROOT/scripts/run_stub.sh" "$ROOT/tests/stub/scenario-landscape.txt" > "$LOG4" 2>&1
rc=$?
[ "$rc" -eq 0 ] && echo "PASS stub run exit code" || { echo "FAIL stub run exit code ($rc)"; failures=$((failures+1)); }
check "$LOG4" "resized to 1680x1264" "InkView reported a rotation"
check "$LOG4" "Моя библиотека" "screens still render after rotation"
shots=$(ls -1 "$HOME/at-shots"/*.png 2>/dev/null | wc -l)
[ "$shots" -ge 4 ] && echo "PASS landscape screenshots ($shots)" || { echo "FAIL landscape screenshots ($shots < 4)"; failures=$((failures+1)); }

echo
if [ "$failures" -eq 0 ]; then
    echo "UI SMOKE OK"
    exit 0
fi
echo "UI SMOKE FAILED ($failures)"
exit 1
