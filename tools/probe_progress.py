#!/usr/bin/env python3
"""Probe how author.today expects reading progress to be reported.

Logs in, opens a reading work, looks at the reader page's own JavaScript, tries the
progress request our app sends, then re-reads the page to see whether the site stored it.
"""
import http.cookiejar
import json
import re
import urllib.error
import urllib.parse
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.1")

jar = http.cookiejar.CookieJar()
opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
opener.addheaders = [("User-Agent", UA)]

lines = [line.strip() for line in open("info", encoding="utf-8-sig") if line.strip()]
login, password = lines[0], lines[1]

# ---- login -----------------------------------------------------------------
page = opener.open(BASE + "/account/login", timeout=40).read().decode("utf-8", "replace")
token = ""
for tag in re.findall(r"<input[^>]*>", page, re.I):
    if "__RequestVerificationToken" in tag:
        token = re.search(r'value="([^"]+)"', tag).group(1)
data = urllib.parse.urlencode({
    "__RequestVerificationToken": token, "Login": login, "Password": password,
    "RememberMe": "True"}).encode()
req = urllib.request.Request(BASE + "/account/login", data=data, method="POST")
req.add_header("Content-Type", "application/x-www-form-urlencoded")
req.add_header("Referer", BASE + "/account/login")
opener.open(req, timeout=40).read()
print("login done")

# ---- find a work in "reading" ---------------------------------------------
lib = opener.open(BASE + "/home/library", timeout=40).read().decode("utf-8", "replace")
ids = re.findall(r'data-work-id="(\d+)"', lib)
print("library works:", ids[:5])
work_id = ids[0]

# ---- reader page -----------------------------------------------------------
reader = opener.open(BASE + "/reader/" + work_id, timeout=40).read().decode("utf-8", "replace")
print("reader page bytes:", len(reader))

def grab(pattern):
    m = re.search(pattern, reader)
    return m.group(1) if m else ""

session_id = grab(r'sessionId:\s*"([^"]+)"')
user_id = grab(r"userId:\s*(\d+)")
chapter_id = grab(r"chapterId:\s*(\d+)")
progress = grab(r"chapterProgress:\s*([\d.]+)")
print("sessionId:", session_id)
print("userId:", user_id)
print("chapterId:", chapter_id, "progress:", progress)

# the site's own code for the progress call
for m in re.finditer(r".{200}update-progress.{300}", reader, re.S):
    print("\n--- JS around update-progress ---")
    print(re.sub(r"\s+", " ", m.group(0))[:520])
    break

# ---- our request -----------------------------------------------------------
def post(url, note):
    req = urllib.request.Request(url, data=b"", method="POST")
    req.add_header("Referer", BASE + "/reader/" + work_id)
    req.add_header("X-Requested-With", "XMLHttpRequest")
    try:
        with opener.open(req, timeout=30) as resp:
            body = resp.read().decode("utf-8", "replace")
            print("%-28s HTTP %s  %s" % (note, resp.status, body[:200]))
            return resp.status, body
    except urllib.error.HTTPError as err:
        body = err.read().decode("utf-8", "replace")
        print("%-28s HTTP %s  %s" % (note, err.code, body[:200]))
        return err.code, body

percent = 77.0
url = (BASE + "/st/v1/reader/update-progress?wId=" + work_id + "&cId=" + chapter_id +
       "&wp=%d&cp=%d&sId=%s&aa=false" % (percent, 50, urllib.parse.quote(session_id)))
post(url, "our POST (query args)")

# ---- did the site take it? -------------------------------------------------
reader2 = opener.open(BASE + "/reader/" + work_id, timeout=40).read().decode("utf-8", "replace")
print("after: chapterId:", grab(r"chapterId:\s*(\d+)") or re.search(r"chapterId:\s*(\d+)", reader2).group(1),
      "progress:", (re.search(r"chapterProgress:\s*([\d.]+)", reader2) or ["", "?"])[1] if re.search(r"chapterProgress:\s*([\d.]+)", reader2) else "?")
