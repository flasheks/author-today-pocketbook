#!/usr/bin/env python3
"""Shift scenario coordinates after the status bar moved content down by 64 px."""
import os

STUB = "/mnt/d/ProgLang/pocketbook/tests/stub"

CHANGES = {
    "scenario-reader.txt": [
        ("touch 600 560", "touch 600 600"),
        ("touch 600 200", "touch 600 245"),
        ("touch 600 350", "touch 600 385"),
        ("touch 600 450", "touch 600 505"),
        ("touch 632 705", "touch 632 770"),
        ("touch 632 405", "touch 632 470"),
        ("touch 600 300", "touch 600 340"),
    ],
    "scenario-status.txt": [
        ("touch 600 560", "touch 600 600"),
        ("touch 600 200", "touch 600 245"),
        ("touch 600 350", "touch 600 385"),
        ("touch 600 450", "touch 600 505"),
    ],
    "scenario-jump-1.txt": [
        ("touch 600 560", "touch 600 600"),
        ("touch 600 200", "touch 600 245"),
        ("touch 600 350", "touch 600 385"),
        ("touch 600 450", "touch 600 505"),
        ("touch 632 705", "touch 632 770"),
    ],
    "scenario-jump-2.txt": [
        ("touch 600 450", "touch 600 505"),
    ],
    "scenario-shelves.txt": [
        ("touch 600 560", "touch 600 600"),
        ("touch 600 200", "touch 600 245"),
        ("touch 600 350", "touch 600 385"),
        ("touch 480 165", "touch 480 221"),
        ("touch 180 165", "touch 180 221"),
    ],
    "scenario-menu-status.txt": [
        ("touch 600 560", "touch 600 600"),
        ("touch 600 200", "touch 600 245"),
        ("touch 600 350", "touch 600 385"),
        ("touch 600 450", "touch 600 505"),
        ("touch 632 555", "touch 632 620"),
        ("touch 632 605", "touch 632 670"),
    ],
    "scenario-e2e.txt": [
        ("touch 600 200", "touch 600 245"),
        ("touch 600 350", "touch 600 385"),
        ("touch 600 300", "touch 600 355"),
    ],
    "scenario-library.txt": [
        ("touch 600 200", "touch 600 355"),
    ],
    "scenario-download.txt": [
        ("touch 600 450", "touch 600 505"),
    ],
}

for name, pairs in CHANGES.items():
    path = os.path.join(STUB, name)
    if not os.path.exists(path):
        print("missing", name)
        continue
    with open(path, encoding="utf-8") as handle:
        text = handle.read()
    for old, new in pairs:
        if old not in text:
            print("  %-24s not found: %s" % (name, old))
            continue
        text = text.replace(old, new)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("patched", name)
