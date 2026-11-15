#!/usr/bin/env python3
"""Grep the author.today JS bundle for the library-state updater and its URL."""
import re
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/mobile.js"
js = open(path, encoding="utf-8", errors="replace").read()
print("bundle bytes:", len(js))

for needle in ("updateLibraryState", "libraryState", "setLibraryState", "reading", "finished"):
    hits = [m.start() for m in re.finditer(re.escape(needle), js)]
    print("\n%-20s hits=%d" % (needle, len(hits)))
    for pos in hits[:3]:
        print("   ...", re.sub(r"\s+", " ", js[max(0, pos - 300):pos + 500]))

print("\n--- quoted urls with library/state/status ---")
urls = set(re.findall(r'"(/[A-Za-z0-9_\-/\.]*?(?:library|state|status)[A-Za-z0-9_\-/\.]*)"', js))
for u in sorted(urls)[:40]:
    print(" ", u)

print("\n--- any quoted api paths ---")
for u in sorted(set(re.findall(r'"(/api/[A-Za-z0-9_\-/\.\{\}:]*)"', js)))[:40]:
    print(" ", u)
