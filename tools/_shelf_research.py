#!/usr/bin/env python3
"""Where does the site switch library shelves, and what state casing is accepted?"""
import http.cookiejar
import json
import re
import urllib.parse
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.0")

js = open("/home/usr/mobile.js", encoding="utf-8", errors="replace").read()
flat = re.sub(r"\s+", " ", js)
print("=== urls mentioning library ===")
for m in sorted(set(re.findall(r'"([^"]*home/library[^"]*)"', flat))):
    print("  ", m)
print("\n=== state= strings ===")
for m in sorted(set(re.findall(r'"([^"]*state=[^"]*)"', flat)))[:20]:
    print("  ", m)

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
work_id = re.search(r'data-work-id="(\d+)"', lib).group(1)
print("\n=== shelf switch markup ===")
for m in re.finditer(r"updateLibraryState", lib):
    print(re.sub(r"\s+", " ", lib[max(0, m.start() - 300):m.start() + 200]))
print("\n=== work page library button ===")
work = op.open(BASE + "/work/" + work_id, timeout=40).read().decode("utf-8", "replace")
for m in list(re.finditer(r"mobile-library-button", work))[:2]:
    print(re.sub(r"\s+", " ", work[max(0, m.start() - 400):m.start() + 500]))
open("/home/usr/work.html", "w", encoding="utf-8").write(work)
print("\nwork id:", work_id)
