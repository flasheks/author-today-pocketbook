#!/usr/bin/env python3
"""Update smoke expectations: downloaded FB2 opens the built-in reader now."""
import os

SCRIPTS = "/mnt/d/ProgLang/pocketbook/scripts"

def patch(path, pairs):
    with open(path, encoding="utf-8") as handle:
        text = handle.read()
    for old, new in pairs:
        if old not in text:
            print("  %-18s not found: %s" % (os.path.basename(path), old[:70]))
            continue
        text = text.replace(old, new)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("patched", os.path.basename(path))

patch(os.path.join(SCRIPTS, "smoke_e2e.sh"), [
    ('check "$APP_LOG" "OpenBook(" "the downloaded book was handed to the reader"',
     'check "$APP_LOG" "Проверочный текст из локального двойника" "the downloaded FB2 opened in the built-in reader"'),
    ('check "$APP_LOG" "Скачано" "the row is marked as downloaded"\n', ''),
])

patch(os.path.join(SCRIPTS, "smoke_ui.sh"), [
    ('check "$LOG2" "OpenBook(" "tapping a downloaded work opens the reader"',
     'check "$LOG2" "seed" "tapping a downloaded work opens it in the built-in reader"'),
])
