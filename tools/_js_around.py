#!/usr/bin/env python3
"""Show the site's own code around reading-progress calls."""
import re
import sys

path = sys.argv[1]
js = open(path, encoding="utf-8", errors="replace").read()

patterns = ["update-progress", "chapterProgress", "saveProgress", "reader/update"]
seen = set()
for pattern in patterns:
    for match in list(re.finditer(pattern, js))[:4]:
        start = max(0, match.start() - 260)
        chunk = js[start:match.start() + 380].replace("\n", " ")
        key = chunk[:120]
        if key in seen:
            continue
        seen.add(key)
        print("=" * 20, pattern, "at", match.start())
        print(chunk)
        print()
