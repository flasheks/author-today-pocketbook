#!/usr/bin/env python3
"""Does author.today accept a progress push? Test on a FINISHED book (least sensitive).

1. GET /reader/<id>                     -> chapterId/chapterProgress the site reports
2. POST reader/update-progress (higher) -> accepted?
3. GET /reader/<id>                     -> did the page move?
4. If not: POST reader/reading-progress-tracking (JSON) and check again
"""
import http.cookiejar
import json
import os
import re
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
                time.sleep(45 + attempt * 30)
                continue
            raise
    raise SystemExit("giving up: " + note)


def post(url, body, note, content_type=None):
    data = body if isinstance(body, bytes) else (body or "").encode()
    req = urllib.request.Request(url, data=data, method="POST")
    req.add_header("X-Requested-With", "XMLHttpRequest")
    req.add_header("Referer", BASE + "/reader/")
    if content_type:
        req.add_header("Content-Type", content_type)
    try:
        with opener.open(req, timeout=30) as resp:
            text = resp.read().decode("utf-8", "replace")
            print("%-26s HTTP %s %s" % (note, resp.status, text[:160].replace("\n", " ")))
            return text
    except urllib.error.HTTPError as err:
        text = err.read().decode("utf-8", "replace")
        print("%-26s HTTP %s %s" % (note, err.code, text[:160].replace("\n", " ")))
        return text


def position(work_id):
    page = get(BASE + "/reader/" + work_id, "reader " + work_id)
    chapter = re.search(r"chapterId:\s*(\d+)", page)
    progress = re.search(r"chapterProgress:\s*([\d.]+)", page)
    session = re.search(r'sessionId:\s*"([^"]+)"', page)
    return (chapter.group(1) if chapter else "", progress.group(1) if progress else "",
            session.group(1) if session else "", page)


library = get(BASE + "/home/library", "library")
login = None
logout = re.search(r'href="/u/([^/"]+)/library"', library)
if logout:
    login = logout.group(1)
print("login:", login)

finished = get(BASE + "/u/%s/library/finished" % login, "finished shelf")
ids = re.findall(r'data-work-id="(\d+)"', finished)
print("finished works:", ids[:4])
work_id = ids[0]

before = position(work_id)
print("before: chapter=%s progress=%s" % (before[0], before[1]))
time.sleep(2)

# 1) live report with a much higher position
url = (BASE + "/st/v1/reader/update-progress?wId=%s&cId=%s&wp=97&cp=97&sId=%s&aa=false"
       % (work_id, before[0], urllib.parse.quote(before[2])))
post(url, "", "update-progress 97")
time.sleep(2)
after1 = position(work_id)
print("after update-progress: chapter=%s progress=%s" % (after1[0], after1[1]))

if after1[1] == before[1] and after1[0] == before[0]:
    # 2) the tracking endpoint the browser uses when its local progress is ahead
    payload = json.dumps({
        "workId": int(work_id), "chapterId": int(before[0]), "chapterProgress": 97.0,
        "workProgress": 97.0, "cachedChapterId": int(before[0]),
        "cachedChapterProgress": float(before[1] or 0)})
    post(BASE + "/st/v1/reader/reading-progress-tracking", payload,
         "tracking (json)", "application/json")
    time.sleep(2)
    after2 = position(work_id)
    print("after tracking: chapter=%s progress=%s" % (after2[0], after2[1]))
