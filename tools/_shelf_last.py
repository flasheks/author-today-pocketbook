#!/usr/bin/env python3
"""Last quick probes for a shelf URL + look at inline scripts in the library page."""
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

def report(label, html):
    ids = re.findall(r'data-work-id="(\d+)"', html)
    print("%-44s works=%d ids=%s" % (label, len(ids), ids[:6]))

for path in ("/home/library/finished", "/home/library/saved", "/home/library/disliked",
             "/u/%s/library/finished" % login,
             "/u/%s/library?shelf=finished" % login,
             "/home/library?state=Finished&format=EBook"):
    try:
        html = op.open(BASE + path, timeout=40).read().decode("utf-8", "replace")
        report(path, html)
    except Exception as e:  # noqa: BLE001
        print(path, "ERR", e)

print("\n=== inline scripts mentioning works/library ===")
for m in re.finditer(r"<script(?![^>]*src)[^>]*>(.*?)</script>", lib, re.S):
    body = re.sub(r"\s+", " ", m.group(1))
    if any(k in body for k in ("library", "works", "shelf", "state")):
        print(body[:600], "\n")
