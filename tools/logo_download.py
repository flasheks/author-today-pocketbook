#!/usr/bin/env python3
"""Download candidate logo bitmaps from author.today and report sizes."""
import os
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.0")

CANDIDATES = [
    "/dist/favicons/android-chrome-512x512.png?v=5A5932gWQQ",
    "/dist/favicons/android-chrome-192x192.png?v=5A5932gWQQ",
    "/dist/favicons/apple-touch-icon-180x180.png?v=5A5932gWQQ",
    "/distCommon/images/at-new-year-logo.png",
    "/distCommon/images/logo.png",
    "/dist/images/logo.png",
    "/distCommon/images/at-logo.png",
]

out_dir = "/mnt/d/ProgLang/pocketbook/build/logo-candidates"
os.makedirs(out_dir, exist_ok=True)

for path in CANDIDATES:
    url = BASE + path
    try:
        req = urllib.request.Request(url, headers={"User-Agent": UA})
        data = urllib.request.urlopen(req, timeout=30).read()
    except Exception as e:  # noqa: BLE001
        print("%-55s ERR %s" % (path, e))
        continue
    kind = "svg" if data[:5] == b"<?xml" or b"<svg" in data[:200] else (
        "png" if data[:4] == b"\x89PNG" else ("jpeg" if data[:2] == b"\xff\xd8" else "?"))
    name = path.split("/")[-1].split("?")[0]
    target = os.path.join(out_dir, name)
    with open(target, "wb") as handle:
        handle.write(data)
    print("%-55s %8d bytes  %s -> %s" % (path, len(data), kind, target))
