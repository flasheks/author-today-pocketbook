#!/usr/bin/env python3
"""Shelf switch handler + which query the library actually honours."""
import http.cookiejar
import re
import urllib.parse
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.0")

js = open("/home/usr/mobile.js", encoding="utf-8", errors="replace").read()
flat = re.sub(r"\s+", " ", js)
idx = flat.find("this.updateLibraryState = function (state, title)")
if idx < 0:
    idx = flat.find("updateLibraryState = function (state")
print("=== switch handler ===")
print(flat[idx:idx + 1800] if idx >= 0 else "not found")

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

variants = [
    "/home/library?state=Finished",
    "/home/library?state=finished",
    "/home/library?state=Reading",
    "/home/library?shelf=finished",
    "/home/library?format=EBook&state=finished",
    "/home/library/state/finished",
]
for path in variants:
    try:
        html = op.open(BASE + path, timeout=40).read().decode("utf-8", "replace")
        ids = re.findall(r'data-work-id="(\d+)"', html)
        sel = re.findall(r"item-link-selected[^>]*>.*?<span>([^<]+)</span>", re.sub(r"\s+", " ", html))
        print("%-42s works=%d ids=%s selected=%s" % (path, len(ids), ids[:6], sel[:2]))
    except Exception as e:  # noqa: BLE001
        print(path, "ERR", e)
