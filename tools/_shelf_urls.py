#!/usr/bin/env python3
"""Try candidate URLs/requests that could return another library shelf."""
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
m = re.search(r"/u/([^/\"]+)/library", lib)
user_path = m.group(1) if m else "me"
print("user path:", user_path)

def report(label, html):
    ids = re.findall(r'data-work-id="(\d+)"', html)
    states = sorted(set(re.findall(r'"state":"([^"]+)"', html)))
    marked = re.findall(r"item-link-selected[^>]*>\s*(?:<i[^>]*></i>)?\s*<span>\s*([^<]+?)\s*</span>", html)
    print("%-46s works=%d states=%s selected=%s" % (label, len(ids), states, marked[:2]))

for path in ("/u/%s/library?state=finished" % user_path,
             "/u/%s/library" % user_path,
             "/home/library/state/finished",
             "/home/library?state=finished&page=1"):
    try:
        html = op.open(BASE + path, timeout=40).read().decode("utf-8", "replace")
        report(path, html)
    except Exception as e:  # noqa: BLE001
        print(path, "ERR", e)

print("\n-- POST variants --")
for path, form in (("/home/library", {"state": "finished"}),
                   ("/home/library/state", {"state": "finished"}),
                   ("/home/library/shelf", {"state": "finished"})):
    body = urllib.parse.urlencode(form).encode()
    r = urllib.request.Request(BASE + path, data=body, method="POST")
    r.add_header("Content-Type", "application/x-www-form-urlencoded")
    r.add_header("Referer", BASE + "/home/library")
    r.add_header("RequestVerificationToken", token or "")
    try:
        resp = op.open(r, timeout=40)
        html = resp.read().decode("utf-8", "replace")
        report("POST %s -> %s" % (path, resp.geturl()), html)
    except Exception as e:  # noqa: BLE001
        print("POST", path, "ERR", e)
