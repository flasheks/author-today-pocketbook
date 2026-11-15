#!/usr/bin/env python3
"""Extract the homeLibrary view-model code from the bundle."""
import re

js = open("/home/usr/mobile.js", encoding="utf-8", errors="replace").read()
flat = re.sub(r"\s+", " ", js)
hits = [m.start() for m in re.finditer(r"homeLibrary", flat)]
print("hits:", len(hits))
seen = set()
for pos in hits[:6]:
    chunk = flat[max(0, pos - 200):pos + 2600]
    key = chunk[:80]
    if key in seen:
        continue
    seen.add(key)
    print("\n=== around %d ===" % pos)
    print(chunk)
