#!/usr/bin/env python3
"""Inspect the library page: shelves, their handlers and any inline JS."""
import http.cookiejar
import re
import sys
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

html = op.open(BASE + "/home/library", timeout=40).read().decode("utf-8", "replace")
open("/home/usr/library.html", "w", encoding="utf-8").write(html)
flat = re.sub(r"\s+", " ", html)

print("len:", len(html))
print("data-work-id count:", len(re.findall(r"data-work-id=", html)))
print("states:", sorted(set(re.findall(r'\"state\":\"([^\"]+)\"', html))))
print("shelf divs:", re.findall(r'class="works[^"]*"', html)[:5])
for m in list(re.finditer(r"Полка", flat))[:2]:
    print("\n--- Полка block ---")
    print(flat[m.start() - 200:m.start() + 900])

print("\n--- handlers mentioning library ---")
for m in list(re.finditer(r"data-bind=\"click: [^\"]*[Ll]ibrary[^\"]*\"", flat))[:6]:
    print(m.group(0))

print("\n--- inline scripts with updateLibraryState ---")
for m in list(re.finditer(r"updateLibraryState", flat))[:4]:
    print(flat[max(0, m.start() - 200):m.start() + 300])
