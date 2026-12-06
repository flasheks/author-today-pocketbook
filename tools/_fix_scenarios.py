#!/usr/bin/env python3
"""Point the scenarios at the new library buttons (cover row + Читать/Скачать)."""
import os

STUB = "/mnt/d/ProgLang/pocketbook/tests/stub"

# row 2 "Читать" button, row 2 "Скачать", row 1 "Читать"
CHANGES = {
    "scenario-reader.txt": [("touch 600 505", "touch 1120 558")],
    "scenario-status.txt": [("touch 600 505", "touch 1120 558")],
    "scenario-jump-1.txt": [("touch 600 505", "touch 1120 558")],
    "scenario-jump-2.txt": [("touch 600 505", "touch 1120 558")],
    "scenario-menu-status.txt": [("touch 600 505", "touch 1120 558")],
    "scenario-e2e.txt": [("touch 600 355", "touch 1120 348")],
    "scenario-download.txt": [("touch 600 505", "touch 1120 650")],
}

for name, pairs in CHANGES.items():
    path = os.path.join(STUB, name)
    with open(path, encoding="utf-8") as handle:
        text = handle.read()
    for old, new in pairs:
        if old not in text:
            print("  %-26s not found: %s" % (name, old))
            continue
        text = text.replace(old, new)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("patched", name)
