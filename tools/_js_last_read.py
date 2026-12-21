#!/usr/bin/env python3
"""Look for the site's notion of "last read book" in its own JavaScript bundle."""
import re
import sys

path = sys.argv[1]
js = open(path, encoding="utf-8", errors="replace").read()

patterns = [
    r"lastRead", r"last-read", r"last_read", r"continueReading", r"continue-reading",
    r"readingHistory", r"readHistory", r"recentBooks", r"recent-books",
    r"reader/[a-z-]+", r"library/[a-z-]+", r"lastOpened", r"last-opened",
]
for pattern in patterns:
    hits = list(re.finditer(pattern, js, re.I))
    if not hits:
        continue
    print("=" * 20, pattern, len(hits), "hits")
    for match in hits[:4]:
        start = max(0, match.start() - 160)
        chunk = js[start:match.start() + 240].replace("\n", " ")
        print(chunk[:420])
        print("--")
