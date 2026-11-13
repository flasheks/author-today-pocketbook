#!/usr/bin/env python3
"""Tiny HTML inspector for author.today debugging.

    python3 tools/inspect_html.py $HOME/at-html/library-anon.html
"""
import os
import re
import sys

path = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser("~/at-html/library-anon.html")
html = open(path, encoding="utf-8", errors="replace").read()

print("file:", path)
print("length:", len(html))
print("work links:", len(re.findall(r"/work/\d+", html)))
print("bookcard blocks:", html.count("bookcard"))
print("account/logout:", html.count("/account/logout"))
print("showLoginModal:", html.count("showLoginModal"))

for i, m in enumerate(re.finditer(r"/work/(\d+)", html)):
    if i >= 3:
        break
    start = max(0, m.start() - 200)
    print("\n--- work/%s context ---" % m.group(1))
    print(re.sub(r"\s+", " ", html[start:m.start() + 500]))

print("\n--- first bookcard-title block ---")
idx = html.find("bookcard-title")
print(re.sub(r"\s+", " ", html[idx:idx + 700]) if idx >= 0 else "(not found)")
