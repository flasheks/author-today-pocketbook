#!/usr/bin/env python3
"""Fetch the reader page and the site's own scripts, looking for the progress call.

Cookies are cached in /home/usr/at-probe-cookies.txt so repeated runs do not log in
again (author.today rate-limits logins with HTTP 429).
"""
import http.cookiejar
import os
import re
import sys
import time
import urllib.parse
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.1")
COOKIES = "/home/usr/at-probe-cookies.txt"

jar = http.cookiejar.LWPCookieJar(COOKIES)
if os.path.exists(COOKIES):
    jar.load(ignore_discard=True, ignore_expires=True)
opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
opener.addheaders = [("User-Agent", UA)]


def get(url, note):
    for attempt in range(3):
        try:
            with opener.open(url, timeout=40) as resp:
                return resp.read().decode("utf-8", "replace")
        except urllib.error.HTTPError as err:
            print("%s: HTTP %s" % (note, err.code))
            if err.code == 429:
                time.sleep(60 + attempt * 30)
                continue
            raise
    raise SystemExit("giving up on " + note)


def library_ok(html):
    return 'data-work-id="' in html or "/account/logout" in html


page = get(BASE + "/home/library", "library")
if not library_ok(page):
    print("logging in")
    login_page = get(BASE + "/account/login", "login page")
    token = ""
    for tag in re.findall(r"<input[^>]*>", login_page, re.I):
        if "__RequestVerificationToken" in tag:
            token = re.search(r'value="([^"]+)"', tag).group(1)
    lines = [line.strip() for line in open("info", encoding="utf-8-sig") if line.strip()]
    data = urllib.parse.urlencode({
        "__RequestVerificationToken": token, "Login": lines[0], "Password": lines[1],
        "RememberMe": "True"}).encode()
    req = urllib.request.Request(BASE + "/account/login", data=data, method="POST")
    req.add_header("Content-Type", "application/x-www-form-urlencoded")
    req.add_header("Referer", BASE + "/account/login")
    opener.open(req, timeout=40).read()
    jar.save(ignore_discard=True, ignore_expires=True)
    page = get(BASE + "/home/library", "library after login")

ids = re.findall(r'data-work-id="(\d+)"', page)
print("works:", ids[:4])
work_id = ids[0]
reader = get(BASE + "/reader/" + work_id, "reader page")
with open("/home/usr/reader-page.html", "w", encoding="utf-8") as handle:
    handle.write(reader)
print("reader page:", len(reader), "bytes")

scripts = re.findall(r'<script[^>]*src="([^"]+)"', reader)
for src in scripts:
    print("script:", src)
    if not src.startswith("http"):
        src = BASE + src if src.startswith("/") else BASE + "/" + src
    js = get(src, "script " + src)
    name = "/home/usr/script-" + re.sub(r"[^A-Za-z0-9]+", "-", src.rsplit("/", 1)[-1])[:60]
    with open(name, "w", encoding="utf-8") as handle:
        handle.write(js)
    hits = [m.start() for m in re.finditer(r"update-progress|chapterProgress|saveProgress", js)]
    print("   bytes:", len(js), "hits:", len(hits), "->", name)
