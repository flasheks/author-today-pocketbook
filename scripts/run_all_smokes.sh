#!/usr/bin/env bash
# Runs the simulator smoke suites one after another and prints the last line of each.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
for s in smoke_update smoke_homesync smoke_reader smoke_status smoke_jump smoke_shelves smoke_shade smoke_menu_status smoke_ui smoke_e2e; do
    log="$HOME/$s.log"
    timeout 600 bash "$ROOT/scripts/$s.sh" > "$log" 2>&1
    code=$?
    printf '%-14s exit=%s  %s\n' "$s" "$code" "$(tail -1 "$log")"
done
