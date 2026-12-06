#!/usr/bin/env python3
"""Update smoke expectations for 1.1 (cover rows, read/download buttons, new home)."""
import os

ROOT = "/mnt/d/ProgLang/pocketbook"
STUB = os.path.join(ROOT, "tests", "stub")
SCRIPTS = os.path.join(ROOT, "scripts")

def patch(path, pairs):
    with open(path, encoding="utf-8") as handle:
        text = handle.read()
    for old, new in pairs:
        if old not in text:
            print("  %-22s not found: %s" % (os.path.basename(path), old[:60]))
            continue
        text = text.replace(old, new)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("patched", os.path.basename(path))

patch(os.path.join(STUB, "scenario-e2e.txt"),
      [("touch 1120 348", "touch 1120 440")])

patch(os.path.join(SCRIPTS, "smoke_e2e.sh"),
      [('"скачано"', '"Скачано"')])

patch(os.path.join(SCRIPTS, "smoke_shade.sh"),
      [('check "$LOG" "touch 600,400" "normal taps still work"',
        'check "$LOG" "touch 600,855" "normal taps still work"')])

patch(os.path.join(SCRIPTS, "smoke_ui.sh"),
      [('check "$LOG2" "1/2" "pagination shows page 1 of 2"',
        'check "$LOG2" "1/3" "pagination shows page 1 of 3 (5 rows with covers)"')])

patch(os.path.join(SCRIPTS, "smoke_reader.sh"),
      [('check "$SERVER_LOG" "GET /work/download?id=2002" "download of the online-only work attempted"\n', ''),
       ('check "$SERVER_LOG" "GET /work/2002" "work page asked why the download was refused"\n', ''),
       ('check "$LOG" "download: empty body" "empty download answer recognised"\n', ''),
       ('check "$LOG" "download reason: allowDownloads=false" "site explained the refusal"\n', ''),
       ('check "$APP_LOG" "Читать здесь" "the app offered to read online"\n', '')])
