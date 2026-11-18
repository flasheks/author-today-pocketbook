#!/usr/bin/env python3
"""Read-only: how does the site paginate the 'all works' shelf?"""
import http.cookiejar
import re
import urllib.parse
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.0")

lines = [l.strip() for l in open("info", encoding="utf-8-sig") if l.strip()]
jar = http.cookiejar.CookieJar()
op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
op.addheaders = [("User-Agent", UA)]
page = op.open(BASE + "/account/login", timeout=40).read().decode("utf-8", "replace")
token = None
for tag in re.findall(r"<input[^>]*>", page, re.I):
    if "__RequestVerificationToken" in tag:
        token = re.search(r'value="([^"]+)"', tag).group(1)
data = urllib.parse.urlencode({"__RequestVerificationToken": token or "", "Login": lines[0],
                               "Password": lines[1], "RememberMe": "True"}).encode()
req = urllib.request.Request(BASE + "/account/login", data=data, method="POST")
req.add_header("Content-Type", "application/x-www-form-urlencoded")
req.add_header("Referer", BASE + "/account/login")
op.open(req, timeout=40).read()

lib = op.open(BASE + "/home/library", timeout=40).read().decode("utf-8", "replace")
login = re.search(r"/u/([^/\"]+)/library", lib).group(1)
base = BASE + "/u/%s/library/all" % login

def ids_of(html):
    return re.findall(r'data-work-id="(\d+)"', html)

first = op.open(base, timeout=40).read().decode("utf-8", "replace")
print("page1 works:", len(ids_of(first)), ids_of(first)[:3])

for path in ("%s?page=2" % base, "%s/2" % base, "%s?p=2" % base):
    try:
        html = op.open(path, timeout=40).read().decode("utf-8", "replace")
        print("%-55s works=%2d first=%s" % (path.replace(BASE, ""), len(ids_of(html)),
                                            ids_of(html)[:3]))
    except Exception as e:  # noqa: BLE001
        print(path, "ERR", e)

flat = re.sub(r"\s+", " ", first)
print("\n--- load more / pagination markers ---")
for marker in ("show-more", "load-more", "LoadMore", "page=", "data-page", "totalCount",
               "allCount", "worksCount"):
    hits = [m.start() for m in re.finditer(marker, flat, re.I)]
    if hits:
        print("%-12s hits=%d" % (marker, len(hits)))
        for pos in hits[:2]:
            print("   ...", flat[max(0, pos - 120):pos + 160])
