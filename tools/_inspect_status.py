#!/usr/bin/env python3
"""Print the status select markup and any form/JS endpoint around it."""
import re
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/work-660236.html"
html = open(path, encoding="utf-8", errors="replace").read()

pos = html.find('name="status')
print("status select at:", pos)
if pos > 0:
    start = max(0, pos - 2000)
    chunk = html[start:pos + 1500]
    print(re.sub(r"\s+", " ", chunk))

print("\n--- forms ---")
for m in re.finditer(r"<form[^>]*>", html):
    print(re.sub(r"\s+", " ", m.group(0)))

print("\n--- api-ish urls ---")
for m in sorted(set(re.findall(r'"(/[a-zA-Z0-9_\-/\.<>\[\]]{3,80})"', html))):
    if any(k in m.lower() for k in ("work", "library", "status", "state", "read", "api")):
        print(m)
