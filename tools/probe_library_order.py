#!/usr/bin/env python3
"""Inspect the site's "reading" shelf: order and any last-read markers."""
import http.cookiejar
import os
import re
import urllib.request

BASE = "https://author.today"
COOKIES = "/home/usr/at-probe-cookies.txt"

jar = http.cookiejar.LWPCookieJar(COOKIES)
if os.path.exists(COOKIES):
    jar.load(ignore_discard=True, ignore_expires=True)
opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
opener.addheaders = [("User-Agent", "Mozilla/5.0 (Linux; U; PocketBook Era) AuthorTodayPB/1.1")]

for url in [BASE + "/home/library", BASE + "/u/id30681446/library/reading"]:
    try:
        html = opener.open(url, timeout=40).read().decode("utf-8", "replace")
    except Exception as exc:  # noqa: BLE001
        print(url, "ERR", exc)
        continue
    print("=" * 20, url, len(html), "bytes")
    ids = re.findall(r'data-work-id="(\d+)"', html)
    print("work order:", ids[:10])
    for marker in ["lastRead", "last-read", "Продолжить", "continue", "readAt",
                   "lastActivity", "updated", "dateTime", "timeago", "data-time"]:
        hits = list(re.finditer(marker, html, re.I))
        if hits:
            chunk = html[max(0, hits[0].start() - 120):hits[0].start() + 160]
            print("marker %-14s x%d: %s" % (marker, len(hits), re.sub(r"\s+", " ", chunk)[:220]))
    # first card in full
    start = html.find('data-work-id=')
    if start >= 0:
        print("first card:", re.sub(r"\s+", " ", html[start:start + 900])[:700])
