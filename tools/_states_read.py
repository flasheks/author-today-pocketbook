#!/usr/bin/env python3
"""Read-only: what states exist and how the current state appears in the library HTML."""
import http.cookiejar
import re
import urllib.parse
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.0")

js = open("/home/usr/mobile.js", encoding="utf-8", errors="replace").read()
i = js.find("libraryStates")
print("=== libraryStates in bundle ===")
print(re.sub(r"\s+", " ", js[max(0, i - 200):i + 900]))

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
open("/home/usr/library.html", "w", encoding="utf-8").write(lib)
print("\n=== token on library page ===")
for tag in re.findall(r"<input[^>]*>", lib, re.I):
    if "__RequestVerificationToken" in tag:
        print(re.sub(r"\s+", " ", tag)[:160])

print("\n=== library item markup ===")
m = re.search(r"data-work-id", lib)
if m:
    print(re.sub(r"\s+", " ", lib[max(0, m.start() - 500):m.start() + 1200]))
else:
    print("no data-work-id; dumping workcard block")
    m = re.search(r"class=\"workcard\"", lib)
    if m:
        print(re.sub(r"\s+", " ", lib[m.start():m.start() + 1600]))
