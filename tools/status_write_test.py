#!/usr/bin/env python3
"""Live check of POST /work/updateLibrary: set a work to 'finished', then restore.

The work's original state is read from the library page and restored at the end.
Usage: cd repo && python3 tools/status_write_test.py
"""
import http.cookiejar
import json
import re
import sys
import urllib.parse
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.0")


def login(op, user, password):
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


def library(op):
    return op.open(BASE + "/home/library", timeout=40).read().decode("utf-8", "replace")


def token_from(page):
    for tag in re.findall(r"<input[^>]*>", page, re.I):
        if "__RequestVerificationToken" in tag:
            return re.search(r'value="([^"]+)"', tag).group(1)
    return ""


def states(page):
    out = {}
    for m in re.finditer(r"data-work='([^']+)'", page):
        try:
            data = json.loads(m.group(1))
        except json.JSONDecodeError:
            continue
        out[str(data.get("id"))] = data.get("state", "")
    return out


def update(op, work_id, state, token):
    body = json.dumps({"ids": [int(work_id)], "state": state}).encode()
    req = urllib.request.Request(BASE + "/work/updateLibrary", data=body, method="POST")
    req.add_header("Content-Type", "application/json; charset=utf-8")
    req.add_header("RequestVerificationToken", token)
    req.add_header("X-Requested-With", "XMLHttpRequest")
    req.add_header("Referer", BASE + "/work/" + work_id)
    try:
        resp = op.open(req, timeout=40)
        return resp.status, resp.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as e:  # noqa: PERF203
        return e.code, e.read().decode("utf-8", "replace")


def main():
    lines = [l.strip() for l in open("info", encoding="utf-8-sig") if l.strip()]
    jar = http.cookiejar.CookieJar()
    op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
    op.addheaders = [("User-Agent", UA)]
    login(op, lines[0], lines[1])

    page = library(op)
    current = states(page)
    if not current:
        sys.exit("no works with data-work in the library")
    work_id, original = next(iter(current.items()))
    print("work:", work_id, "state:", original)

    target = "finished" if original != "finished" else "reading"
    status, body = update(op, work_id, target, token_from(page))
    print("POST state=%s -> HTTP %s: %s" % (target, status, body[:300]))

    after = states(library(op))
    print("state after:", after.get(work_id))

    status, body = update(op, work_id, original or "None", token_from(library(op)))
    print("restore state=%s -> HTTP %s: %s" % (original, status, body[:200]))
    print("state restored:", states(library(op)).get(work_id))

    if after.get(work_id) == target:
        print("RESULT: OK")
    else:
        print("RESULT: FAILED")


if __name__ == "__main__":
    main()
