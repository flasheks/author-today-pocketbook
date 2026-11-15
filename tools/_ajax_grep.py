#!/usr/bin/env python3
"""Inspect AjaxUtils.post and the library item markup (current state)."""
import re
import sys

js = open("/home/usr/mobile.js", encoding="utf-8", errors="replace").read()
pretty = re.sub(r"\s+", " ", js)

i = pretty.find("function AjaxUtils")
if i < 0:
    i = pretty.find("AjaxUtils =")
print("AjaxUtils at", i)
print(pretty[i:i + 2500] if i >= 0 else "not found")

print("\n=== library html: data-work / state ===")
html = open("/tmp/library.html", encoding="utf-8", errors="replace").read()
for m in list(re.finditer(r"data-work-id", html))[:2]:
    pos = m.start()
    print(re.sub(r"\s+", " ", html[max(0, pos - 400):pos + 900]))
