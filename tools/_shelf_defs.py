#!/usr/bin/env python3
"""Print every definition of updateLibraryState in the bundle with context."""
import re

js = open("/home/usr/mobile.js", encoding="utf-8", errors="replace").read()
flat = re.sub(r"\s+", " ", js)
positions = [m.start() for m in re.finditer(r"updateLibraryState = function", flat)]
print("definitions:", len(positions))
for i, pos in enumerate(positions):
    print("\n--- #%d ---" % i)
    print(flat[pos:pos + 1200])

print("\n=== quoted urls with 'libr' ===")
for u in sorted(set(re.findall(r'"([A-Za-z0-9_\-/\.]*[Ll]ibrar[A-Za-z0-9_\-/\.]*)"', flat))):
    print("  ", u)
