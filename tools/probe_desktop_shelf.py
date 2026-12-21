#!/usr/bin/env python3
"""Dump the card markup of the site's desktop "reading" shelf to find ordering clues."""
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

html = opener.open(BASE + "/u/id30681446/library/reading", timeout=40).read().decode("utf-8", "replace")

ids = re.findall(r'id="work-(\d+)"', html)
if not ids:
    ids = re.findall(r'href="/work/(\d+)"', html)
print("work ids in page order:", ids[:12])

# print every date-like attribute/text near the cards
for marker in ["date", "Date", "time", "Time", "прочитан", "Прочитан", "обновлен", "Обновлен"]:
    hits = list(re.finditer(marker, html))
    print("%-10s hits: %d" % (marker, len(hits)))

start = html.find('id="work-')
if start < 0:
    start = html.find('href="/work/')
print("\nfirst card chunk:\n", re.sub(r"\s+", " ", html[max(0, start - 200):start + 1400])[:1200])
