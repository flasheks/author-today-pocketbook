#!/usr/bin/env python3
"""Re-point scenario taps for the 1.1 menu card and the six-button filter row.

Reader menu items (after the cover card): resume 360..480, toc 496..616,
status 632..752, settings 768..888, library 904..1024, exit 1040..1160.
Library filter row (6 buttons, width 187, gap 12) centres:
Все 133, Читаю 332, Прочитано 531, Отложено 730, Не интересно 929, Скачанные 1128.
"""
import os

STUB = "/mnt/d/ProgLang/pocketbook/tests/stub"

CHANGES = {
    "scenario-reader.txt": [
        ("touch 632 920", "touch 632 964"),
        ("touch 632 470", "touch 632 556"),
        ("touch 632 770", "touch 632 828"),
    ],
    "scenario-jump-1.txt": [("touch 632 920", "touch 632 964")],
    "scenario-menu-status.txt": [("touch 632 555", "touch 632 692")],
    "scenario-shelves.txt": [
        ("touch 153 221", "touch 133 221"),
        ("touch 631 221", "touch 531 221"),
        ("touch 392 221", "touch 332 221"),
    ],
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
