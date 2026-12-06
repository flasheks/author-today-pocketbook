#!/usr/bin/env python3
"""Print the ReadingProgressUtils part of the site bundle: how the browser pushes progress."""
import re

path = "/home/usr/script-bundle-v-74MnqkJBEqDbdzcY4rpmOVDddGe4cix1-B5WCoq4RlM1"
js = open(path, encoding="utf-8", errors="replace").read()

start = js.find("ReadingProgressUtils.check")
if start < 0:
    start = js.find("reading-progress-tracking")
start = max(0, start - 1500)
print(js[start:start + 4200])
