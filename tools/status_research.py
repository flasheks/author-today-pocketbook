#!/usr/bin/env python3
"""Research: how author.today exposes work statuses and reading progress.

Logs in with credentials from ./info (first two non-empty lines) and dumps the
markup around status-related strings on a work page, plus any JS endpoints found.

Usage: python3 tools/status_research.py
"""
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
    if len(lines) < 2:
        sys.exit("need two non-empty lines in info: login and password")
    return lines[0], lines[1]


def opener():
    jar = http.cookiejar.CookieJar()
    op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
    op.addheaders = [("User-Agent", UA), ("Accept-Language", "ru-RU,ru;q=0.9")]
    return op


def login(op, user, password):
    page = op.open(BASE + "/account/login", timeout=40).read().decode("utf-8", "replace")
    token = None
    for tag in re.findall(r"<input[^>]*>", page, re.I):
        if "__RequestVerificationToken" in tag:
            token = re.search(r'value="([^"]+)"', tag).group(1)
    data = urllib.parse.urlencode({
        "__RequestVerificationToken": token or "",
        "Login": user,
        "Password": password,
        "RememberMe": "True",
    }).encode()
    req = urllib.request.Request(BASE + "/account/login", data=data, method="POST")
    req.add_header("Content-Type", "application/x-www-form-urlencoded")
    req.add_header("Referer", BASE + "/account/login")
    body = op.open(req, timeout=40).read().decode("utf-8", "replace")
    if '"isSuccessful": true' not in body and '"isSuccessful":true' not in body:
        print("login response:", body[:300])
    return body


def main():
    user, password = credentials()
    op = opener()
    print("login:", "ok" if '"isSuccessful": true' in login(op, user, password).replace("\n", "") else "check")

    lib = op.open(BASE + "/home/library", timeout=40).read().decode("utf-8", "replace")
    print("library len:", len(lib), "url:", BASE + "/home/library")

    ids = re.findall(r"/work/(\d+)", lib) or re.findall(r"data-work-id=\"(\d+)\"", lib)
    print("work ids on the page:", ids[:5])
    if not ids:
        sys.exit("no works in the library")
    work_id = ids[0]

    page = op.open(BASE + "/work/" + work_id, timeout=40).read().decode("utf-8", "replace")
    open("/tmp/work-%s.html" % work_id, "w", encoding="utf-8").write(page)
    print("work page len:", len(page), "saved /tmp/work-%s.html" % work_id)

    for marker in ("Читаю", "Прочитано", "Буду читать", "Отлож", "статус", "status", "readingStatus",
                   "setStatus", "markRead", "progress"):
        hits = [m.start() for m in re.finditer(marker, page, re.I)]
        print("marker %-14s hits=%d" % (marker, len(hits)))
        for pos in hits[:3]:
            snippet = re.sub(r"\s+", " ", page[max(0, pos - 160):pos + 200])
            print("   ...", snippet)

    for url in set(re.findall(r'(?:src|href)="([^"]*\.js[^"]*)"', page)):
        print("script:", url)


if __name__ == "__main__":
    main()
