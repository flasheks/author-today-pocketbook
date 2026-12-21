#!/usr/bin/env python3
"""Look at the dates / order around the site's library cards."""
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
opener.addheaders = [("User-Agent", "Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 "
                                    "(KHTML, like Gecko) AuthorTodayPB/1.0")]

for url in [BASE + "/home/library",
            BASE + "/u/id30681446/library/reading?page=1"]:
    html = opener.open(url, timeout=40).read().decode("utf-8", "replace")
    print("=" * 20, url, len(html))
    print("data-work-id order:", re.findall(r'data-work-id="(\d+)"', html)[:12])
    print("id=work order    :", re.findall(r'id="work-(\d+)"', html)[:12])
    for match in list(re.finditer(r"Прочитан|прочитан|обновлен|date", html))[:8]:
        chunk = html[max(0, match.start() - 90):match.start() + 120]
        print("  ", re.sub(r"\s+", " ", chunk)[:200])
    if "data-work-id" in html:
        start = html.find("data-work-id=")
        print("card:", re.sub(r"\s+", " ", html[start - 80:start + 800])[:600])
