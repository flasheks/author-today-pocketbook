#!/usr/bin/env python3
"""Collect JS from author.today and look for the work-status endpoint."""
import http.cookiejar
import re
import sys
import urllib.parse
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.0")


def credentials(path="info"):
    lines = [l.strip() for l in open(path, encoding="utf-8-sig") if l.strip()]
    return lines[0], lines[1]


jar = http.cookiejar.CookieJar()
op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
op.addheaders = [("User-Agent", UA)]

user, password = credentials()
page = op.open(BASE + "/account/login", timeout=40).read().decode("utf-8", "replace")
token = None
for tag in re.findall(r"<input[^>]*>", page, re.I):
    if "__RequestVerificationToken" in tag:
        token = re.search(r'value="([^"]+)"', tag).group(1)
data = urllib.parse.urlencode({"__RequestVerificationToken": token or "", "Login": user,
                               "Password": password, "RememberMe": "True"}).encode()
req = urllib.request.Request(BASE + "/account/login", data=data, method="POST")
req.add_header("Content-Type", "application/x-www-form-urlencoded")
req.add_header("Referer", BASE + "/account/login")
op.open(req, timeout=40).read()

lib = op.open(BASE + "/home/library", timeout=40).read().decode("utf-8", "replace")
open("/tmp/library.html", "w", encoding="utf-8").write(lib)

print("=== library: state/status snippets ===")
for marker in ("data-bind=\"value: state\"", "library-state", "workState", "setState", "status",
               "Читаю", "Прочитано"):
    hits = [m.start() for m in re.finditer(re.escape(marker), lib)]
    print("%-28s hits=%d" % (marker, len(hits)))
    for pos in hits[:2]:
        print("   ...", re.sub(r"\s+", " ", lib[max(0, pos - 200):pos + 260]))

scripts = set(re.findall(r'<script[^>]+src="([^"]+)"', lib))
print("\n=== scripts ===")
for s in scripts:
    print(s)

for s in sorted(scripts):
    if ".js" not in s:
        continue
    url = s if s.startswith("http") else BASE + s
    try:
        js = op.open(url, timeout=60).read().decode("utf-8", "replace")
    except Exception as e:  # noqa: BLE001
        print("skip", url, e)
        continue
    print("\n--- %s (%d bytes) ---" % (url, len(js)))
    for pat in (r'"/[a-zA-Z0-9_\-/]*api[a-zA-Z0-9_\-/]*"', r'"/[a-zA-Z0-9_\-/]*state[a-zA-Z0-9_\-/]*"',
                r'"/[a-zA-Z0-9_\-/]*status[a-zA-Z0-9_\-/]*"'):
        for m in sorted(set(re.findall(pat, js)))[:20]:
            print("  ", m)
