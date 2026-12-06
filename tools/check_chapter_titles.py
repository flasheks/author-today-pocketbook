#!/usr/bin/env python3
"""Read-only check: do the FB2 chapter titles match the site's chapter list?

Compares the downloaded FB2 of a work with the chapter list from /reader/<id>.
"""
import http.cookiejar
import os
import re
import sys
import unicodedata
import urllib.request
import zipfile

BASE = "https://author.today"
COOKIES = "/home/usr/at-probe-cookies.txt"
work_id = sys.argv[1]
fb2_path = sys.argv[2]

jar = http.cookiejar.LWPCookieJar(COOKIES)
if os.path.exists(COOKIES):
    jar.load(ignore_discard=True, ignore_expires=True)
opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
opener.addheaders = [("User-Agent", "AuthorTodayPB/1.1")]

page = opener.open(BASE + "/reader/" + work_id, timeout=40).read().decode("utf-8", "replace")
m = re.search(r"chapters:\s*(\[.*?\])\s*,\s*chapterProgress", page, re.S)
site_titles = []
if m:
    import json
    data = json.loads(m.group(1))
    site_titles = [c.get("title", "") for c in data]
print("site chapters:", len(site_titles))
for i, title in enumerate(site_titles[:6]):
    print("  %2d %s" % (i + 1, title))

xml = None
if fb2_path.endswith(".zip"):
    with zipfile.ZipFile(fb2_path) as zf:
        names = [n for n in zf.namelist() if n.lower().endswith(".fb2")]
        xml = zf.read(names[0]).decode("utf-8", "replace")
else:
    xml = open(fb2_path, encoding="utf-8", errors="replace").read()

local_titles = []
for match in re.finditer(r"<section[^>]*>(.*?)</section>", xml, re.S):
    title = re.search(r"<title>(.*?)</title>", match.group(1), re.S)
    if not title:
        continue
    text = re.sub(r"<[^>]+>", " ", title.group(1))
    text = re.sub(r"\s+", " ", text).strip()
    if text:
        local_titles.append(text)
print("fb2 chapters:", len(local_titles))
for i, title in enumerate(local_titles[:6]):
    print("  %2d %s" % (i + 1, title))


def norm(value):
    return unicodedata.normalize("NFKC", value).strip().lower()


site_norm = [norm(t) for t in site_titles]
matched = sum(1 for t in local_titles if norm(t) in site_norm)
print("title matches: %d of %d local chapters" % (matched, len(local_titles)))
