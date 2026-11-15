#!/usr/bin/env python3
"""Read-only research: library filter states, URLs and per-shelf markup."""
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

js = open("/home/usr/mobile.js", encoding="utf-8", errors="replace").read()
for m in re.finditer(r"libraryStates", js):
    chunk = re.sub(r"\s+", " ", js[max(0, m.start() - 120):m.start() + 700])
    if "state:" in chunk or "title:" in chunk:
        print("JS:", chunk[:700], "\n")

def count(page_html):
    ids = re.findall(r'data-work-id="(\d+)"', page_html)
    states = re.findall(r'"state":"([^"]+)"', page_html)
    return len(ids), sorted(set(states)), ids[:6]

for state in ("", "reading", "finished", "planned", "postponed", "None", "any"):
    url = BASE + "/home/library" + (("?state=" + state) if state else "")
    try:
        html = op.open(url, timeout=40).read().decode("utf-8", "replace")
        n, st, ids = count(html)
        print("%-10s works=%d states=%s ids=%s" % (state or "(default)", n, st, ids))
    except Exception as e:  # noqa: BLE001
        print(state, "ERR", e)

lib = op.open(BASE + "/home/library", timeout=40).read().decode("utf-8", "replace")
open("/home/usr/library.html", "w", encoding="utf-8").write(lib)
print("\nlinks with state=")
for m in sorted(set(re.findall(r'href="([^"]*state=[^"]*)"', lib)))[:20]:
    print(" ", m)
