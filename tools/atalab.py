#!/usr/bin/env python3
"""author.today probe: checks the exact HTTP flow the PocketBook app uses.

Runs on a normal PC (Python 3.8+, stdlib only). Purpose: verify login, dump the
library HTML and test downloading before we debug anything on the e-reader.

Examples
--------
    python3 tools/atalab.py --login me@example.com
    python3 tools/atalab.py --login me@example.com --dump library.html
    python3 tools/atalab.py --login me@example.com --download 675805:fb2

The password is asked interactively (getpass) unless --password is given.
Nothing is stored on disk except the files you explicitly ask for.
"""

import argparse
import getpass
import html
import http.cookiejar
import os
import re
import sys
import urllib.parse
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.0")


def make_opener():
    jar = http.cookiejar.CookieJar()
    opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
    opener.addheaders = [("User-Agent", UA), ("Accept-Language", "ru-RU,ru;q=0.9")]
    return opener


def get(opener, url):
    with opener.open(url, timeout=40) as resp:
        return resp.geturl(), resp.read()


def post_form(opener, url, fields, referer=None):
    data = urllib.parse.urlencode(fields).encode()
    req = urllib.request.Request(url, data=data, method="POST")
    if referer:
        req.add_header("Referer", referer)
    req.add_header("Content-Type", "application/x-www-form-urlencoded")
    with opener.open(req, timeout=40) as resp:
        return resp.geturl(), resp.read()


def find_token(page):
    for tag in re.findall(r"<input[^>]*>", page, re.I):
        if '__RequestVerificationToken' in tag:
            m = re.search(r'value="([^"]+)"', tag)
            if m:
                return m.group(1)
    return None


def visible_error(page):
    m = re.search(r'error-messages"[^>]*>(.*?)</ul>', page, re.S | re.I)
    if not m:
        return None
    text = re.sub(r"<[^>]+>", " ", m.group(1))
    text = html.unescape(re.sub(r"\s+", " ", text)).strip()
    return text or None


def logged_in(page):
    return "showLoginModal" not in page


def login(opener, user, password, code=None):
    _, page = get(opener, BASE + "/account/login")
    token = find_token(page.decode("utf-8", "replace"))
    if not token:
        sys.exit("! antiforgery token not found - site layout changed?")
    fields = {
        "__RequestVerificationToken": token,
        "Login": user,
        "Password": password,
        "RememberMe": "True",
    }
    if code:
        fields["Code"] = code
    url, body = post_form(opener, BASE + "/account/login", fields,
                          referer=BASE + "/account/login")
    text = body.decode("utf-8", "replace")
    _, lib = get(opener, BASE + "/home/library")
    lib_text = lib.decode("utf-8", "replace")
    if logged_in(lib_text):
        print("+ login OK (redirect: %s)" % url)
        return lib_text
    err = visible_error(text)
    print("! login failed: %s" % (err or "no error text, maybe an e-mail code is required"))
    sys.exit(2)


def parse_library(page):
    works, seen = [], set()
    for m in re.finditer(r'href="/work/(\d+)"', page):
        wid = m.group(1)
        if wid in seen:
            continue
        anchor_start = page.rfind("<a", 0, m.start())
        title = ""
        if anchor_start >= 0:
            close = page.find("</a>", anchor_start)
            if close > 0:
                title = re.sub(r"<[^>]+>", " ", page[anchor_start:close])
                title = html.unescape(re.sub(r"\s+", " ", title)).strip()
        author = ""
        ap = page.find('href="/u/', m.end())
        if ap != -1 and ap - m.end() < 4000:
            a_start = page.rfind("<a", 0, ap)
            a_end = page.find("</a>", a_start)
            if a_start >= 0 and a_end > 0:
                author = html.unescape(re.sub(r"<[^>]+>", " ", page[a_start:a_end])).strip()
        seen.add(wid)
        works.append((wid, title or "(no title)", author))
    return works


def download(opener, wid, fmt, out):
    url = "%s/work/download?id=%s&type=%s&trial=False&fileName=atalab-b%s&withoutImages=True" % (
        BASE, wid, fmt, wid)
    with opener.open(url, timeout=600) as resp:
        ctype = resp.headers.get("Content-Type", "")
        disp = resp.headers.get("Content-Disposition", "")
        data = resp.read()
    head = data[:400].lower()
    if b"<!doctype html" in head or b"<html" in head:
        sys.exit("! server returned an HTML page instead of a book (auth/entitlement issue)")
    if not out:
        out = "at-b%s.%s" % (wid, fmt)
    with open(out, "wb") as f:
        f.write(data)
    print("+ saved %s (%d bytes) type=%s disp=%s" % (out, len(data), ctype, disp))


def main():
    ap = argparse.ArgumentParser(description="author.today HTTP probe")
    ap.add_argument("--login", required=True)
    ap.add_argument("--password")
    ap.add_argument("--code", help="e-mail confirmation code, if the site asks for one")
    ap.add_argument("--dump", help="save the /home/library HTML to this file")
    ap.add_argument("--download", help="WORKID:fb2|epub")
    ap.add_argument("--out", help="output file for --download")
    args = ap.parse_args()

    password = args.password or getpass.getpass("author.today password: ")
    opener = make_opener()
    page = login(opener, args.login, password, args.code)

    if args.dump:
        with open(args.dump, "w", encoding="utf-8") as f:
            f.write(page)
        print("+ library HTML saved to %s" % args.dump)

    works = parse_library(page)
    print("+ library entries found: %d" % len(works))
    for wid, title, author in works[:40]:
        print("  %-8s %-60.60s %s" % (wid, title, author))
    if not works:
        print("! parser found nothing - inspect --dump output (layout may differ)")

    if args.download:
        wid, _, fmt = args.download.partition(":")
        download(opener, wid, fmt or "fb2", args.out)


if __name__ == "__main__":
    main()
