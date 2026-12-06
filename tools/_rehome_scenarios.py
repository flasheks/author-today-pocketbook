#!/usr/bin/env python3
"""Re-point the home-screen taps after the 1.1 layout (logo + centred buttons).

Portrait home buttons: library 790..920, login 946..1076, settings 1102..1232,
exit 1258..1388. Landscape: library 625..720, login 734..829, settings 843..938.
"""
import os

STUB = "/mnt/d/ProgLang/pocketbook/tests/stub"

# (file, old line, new line) - exact strings, applied only where present
CHANGES = [
    # home: library / settings / login / exit
    ("scenario-home.txt", "touch 600 400", "touch 600 855"),
    ("scenario-home.txt", "touch 600 750", "touch 600 1165"),
    ("scenario-shade.txt", "touch 600 400", "touch 600 855"),
    ("scenario-cookie.txt", "touch 600 400", "touch 600 855"),
    ("scenario-download.txt", "touch 600 400", "touch 600 855"),
    ("scenario-library.txt", "touch 600 400", "touch 600 855"),
    ("scenario-jump-2.txt", "touch 600 400", "touch 600 855"),
    ("scenario-e2e.txt", "touch 600 560", "touch 600 1010"),
    ("scenario-reader.txt", "touch 600 600", "touch 600 1010"),
    ("scenario-status.txt", "touch 600 600", "touch 600 1010"),
    ("scenario-jump-1.txt", "touch 600 600", "touch 600 1010"),
    ("scenario-menu-status.txt", "touch 600 600", "touch 600 1010"),
    ("scenario-shelves.txt", "touch 600 600", "touch 600 1010"),
    ("scenario-landscape.txt", "touch 600 585", "touch 600 890"),
]

by_file = {}
for name, old, new in CHANGES:
    by_file.setdefault(name, []).append((old, new))

for name, pairs in by_file.items():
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
