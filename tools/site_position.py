#!/usr/bin/env python3
"""Show the position author.today currently stores for a work."""
import http.cookiejar
import os
import re
import sys
import urllib.request

BASE = "https://author.today"
COOKIES = "/home/usr/at-probe-cookies.txt"

work_id = sys.argv[1]
jar = http.cookiejar.LWPCookieJar(COOKIES)
if os.path.exists(COOKIES):
    jar.load(ignore_discard=True, ignore_expires=True)
opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
opener.addheaders = [("User-Agent", "AuthorTodayPB/1.1")]

page = opener.open(BASE + "/reader/" + work_id, timeout=40).read().decode("utf-8", "replace")
chapter = re.search(r"chapterId:\s*(\d+)", page)
progress = re.search(r"chapterProgress:\s*([\d.]+)", page)
print("work", work_id, "chapter", chapter.group(1) if chapter else "?",
      "progress", progress.group(1) if progress else "?")
