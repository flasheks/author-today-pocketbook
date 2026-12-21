#!/usr/bin/env python3
"""Fake author.today for end-to-end runs in the qemu simulator.

Implements just enough of the real protocol (see docs/author-today-api.md):
  GET  /                       -> 200 "ok"            (diagnostics net check)
  GET  /account/login          -> HTML with CSRF token
  POST /account/login          -> JSON {"isSuccessful": true} + session cookie
  GET  /home/library           -> book card markup (requires the cookie)
  GET  /work/download?...      -> FB2 file (requires the cookie); id=2002 answers
                                  200 with an empty body, like a work whose author
                                  disabled downloading
  GET  /work/<id>              -> buy-button params (allowDownloads/isPurchased)
  GET  /reader/<workId>        -> reader page with the embedded chapter list
  GET  /reader/<workId>/chapter?id=<id> -> XOR-obfuscated chapter text + Reader-Secret

Usage: python3 tests/stub/fake_server.py --port 8099
"""

import argparse
import json
import os
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

FB2 = (
    '<?xml version="1.0" encoding="utf-8"?>\n'
    '<FictionBook xmlns="http://www.gribuser.ru/xml/fictionbook/2.0">'
    "<description><title-info><book-title>Наследник уровня ХI</book-title>"
    "<author><first-name>Андрей</first-name><last-name>Еслер</last-name></author>"
    "</title-info></description>"
    "<body>"
    "<section><title><p>Глава 1. Начало</p></title>"
    "<p>Проверочный текст из локального двойника author.today.</p></section>"
    "<section><title><p>Глава 2. Продолжение</p></title>"
    "<p>Второй раздел локального FB2.</p></section>"
    "</body></FictionBook>\n"
)

LOGIN_PAGE = """<!DOCTYPE html><html><head><title>Вход</title></head><body>
<form id="loginForm" action="/account/login" method="POST">
  <input name="__RequestVerificationToken" type="hidden" value="fake-token-42" />
  <input type="text" name="Login" />
  <input type="password" name="Password" />
  <input name="RememberMe" type="hidden" value="True" />
  <button type="submit">Войти</button>
</form></body></html>"""

# The same markup the real site serves to the app's PocketBook user agent: the
# mobile "Моя библиотека" shelf. Note there are no /work/ links here - the id is on
# data-work-id, the title/author are plain divs, and the menu logs out with JS.
# This is exactly the layout the app has to understand on the device.
# The same markup the real site serves to the app's PocketBook user agent: the
# mobile "Моя библиотека" shelf. Ids live on data-work-id, titles/authors are plain
# divs, and the shelf state sits in data-work. Shelves are selected by path:
# /u/<login>/library/<state> (reading | saved | finished | disliked).
WORKS = [
    (2001, "Наследник уровня ХI", "Андрей Еслер, Сириус Дрейк", "reading"),
    (2002, "Другая жизнь Ромы Гончарова 7", "Поток Нейтрино", "reading"),
    (2003, "Прочитанная книга", "Иван Автор", "finished"),
]

LIBRARY_HEAD = """<!DOCTYPE html><html><head><title>Моя библиотека / Иван Читатель</title></head><body>
<input name="__RequestVerificationToken" type="hidden" value="fake-csrf-42" />
<div class="works shelf fixed-size-workcards">
"""

LIBRARY_TAIL = """</div>
<div class="menu"><a href="#" onclick="app.logOff();">Выйти</a></div>
</body></html>"""


def library_page(state="reading"):
    cards = []
    for work_id, title, author, _state in WORKS:
        if state != "all" and STATES.get(str(work_id), "reading") != state:
            continue
        cards.append(
            '<div class="workcard no-status" data-work-id="%d" '
            'data-work=\'{"id":%d,"state":"%s","isLiked":false,"marks":[],"format":"EBook"}\'>'
            '<div class="work-cover-wrapper"><div class="work-cover"><div class="work-cover-content">'
            '<img src="/cover/%d.jpg" alt="" class="cover-image ebook-cover-image" /></div></div></div>'
            "<div class=\"workcard-title\">%s</div>"
            "<div class=\"workcard-authors\">%s</div></div>"
            % (work_id, work_id, STATES.get(str(work_id), "reading"), work_id, title, author)
        )
    return LIBRARY_HEAD + "\n".join(cards) + LIBRARY_TAIL


# Library states the fake site knows about; work/updateLibrary changes them.
STATES = {str(w[0]): w[3] for w in WORKS}


# ---- online reader -----------------------------------------------------------
# The same scheme as the real site: the page carries userId and the chapter list,
# the chapter endpoint returns XOR-obfuscated text keyed by the Reader-Secret
# header (reverse(secret) + "@_@" + userId, per UTF-16 unit see reader.cpp).
# Minimal 1x1 grey JPEG, enough for the app's magic-byte check and for the file cache.
COVER_JPEG = bytes.fromhex(
    "ffd8ffe000104a46494600010100000100010000ffdb004300080606070605080707070909080a0c"
    "140d0c0b0b0c1912130f141d1a1f1e1d1a1c1c20242e2720222c231c1c2837292c30313434341f27"
    "393d38323c2e333432ffc0000b080001000101011100ffc4001f000001050101010101010000000000"
    "00000102030405060708090a0bffc400b5100002010303020403050504040000017d01020300041105"
    "122131410613516107227114328191a1082342b1c11552d1f02433627282090a161718191a25262728"
    "292a3435363738393a434445464748494a535455565758595a636465666768696a737475767778797a"
    "838485868788898a92939495969798999aa2a3a4a5a6a7a8a9aab2b3b4b5b6b7b8b9bac2c3c4c5c6"
    "c7c8c9cad2d3d4d5d6d7d8d9dae1e2e3e4e5e6e7e8e9eaf1f2f3f4f5f6f7f8f9faffda0008010100"
    "003f00fbfeffd9")

READER_SECRET = "ZmFrZS1zZWNyZXQtbG9jYWwtZG91Ymxl"
READER_USER_ID = 4242
READER_SESSION_ID = "00000000-1111-2222-3333-444444444444"
ONLINE_ONLY_WORK = "2002"

READER_CHAPTERS = [
    {"id": 3001, "title": "Глава 1", "textLength": 3200},
    {"id": 3002, "title": "Глава 2", "textLength": 2600},
    {"id": 3003, "title": "Глава 3", "textLength": 1800},
]

READER_TEXT = {
    3001: "<p>Это текст из локального двойника author.today.</p>"
          "<p>Он нужен, чтобы проверить разбор главы, переносы строк и листание страниц "
          "на заглушке InkView.</p>"
          + "".join("<p>Строка %d: проверка пагинации в приложении, где текст забирается "
                    "из интернета, а не из скачанного файла.</p>" % i for i in range(1, 25)),
    3002: "<p>Вторая глава локального двойника.</p><p>Короткий текст, чтобы проверить "
          "переход между главами и сохранение позиции.</p>",
    3003: "<p>Третья, последняя глава.</p>",
}

# The work page of the online-only book: allowDownloads=false, isPurchased=true
# (this is what the app asks for after an empty download answer).
WORK_PAGE = """<!DOCTYPE html><html><head><title>Только онлайн</title></head><body>
<div class="work">
  <buy-button
     params='{"price":0.0,"workId":2002,"workTitle":"Только онлайн","workStatus":"Sales",
              "allowDownloads":false,"isPurchased":true,"downloadText":""}'>
  </buy-button>
</div></body></html>"""


def reader_page(work_id, title, author):
    chapters = json.dumps(READER_CHAPTERS, ensure_ascii=True)
    # The "last read" position the site serves: another device can point further,
    # which is what the app must offer to jump to (see READER-START-* env vars).
    start_index = int(os.environ.get("FAKE_START_CHAPTER", "0"))
    if start_index < 0 or start_index >= len(READER_CHAPTERS):
        start_index = 0
    start_progress = float(os.environ.get("FAKE_START_PROGRESS", "42.5"))
    return (
        "<!DOCTYPE html><html><head><title>%s</title></head><body>\n"
        "<script>app.setOptions({ isAuthenticated: true, emailConfirmed: true, "
        'rootUrl: "/", userId: %d, prodEnv: true, isApp: true, webApiUrl: "/api/" });</script>\n'
        "<script>var readerOptions = { workId: %s, workTitle: %s, workForm: \"Novel\", "
        "authorName: %s, protection: true, chapterId: %d, chapters: %s, "
        'chapterProgress: %s, nextSeriesWorkId: "0", sessionId: "%s" };</script>\n'
        "</body></html>\n"
    ) % (title, READER_USER_ID, work_id, json.dumps(title), json.dumps(author),
         READER_CHAPTERS[start_index]["id"], chapters, start_progress, READER_SESSION_ID)


def xor_chapter(text):
    key = READER_SECRET[::-1] + "@_@" + str(READER_USER_ID)
    return "".join(chr(ord(c) ^ ord(key[i % len(key)])) for i, c in enumerate(text))


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *args):  # keep the log greppable
        sys.stderr.write("REQ %s %s\n" % (self.command, self.path))
        sys.stderr.flush()

    def _send(self, code, body, content_type="text/html; charset=utf-8", extra=None):
        data = body.encode("utf-8") if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        for name, value in (extra or {}).items():
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(data)

    def _authorised(self):
        return "session=fake-ok" in (self.headers.get("Cookie") or "")

    def do_GET(self):
        parsed = urlparse(self.path)
        path = parsed.path
        query = parse_qs(parsed.query)
        if path == "/":
            self._send(200, "ok", "text/plain; charset=utf-8")
        elif path == "/account/login":
            self._send(200, LOGIN_PAGE)
        elif path == "/home/library":
            if not self._authorised():
                self._send(200, LOGIN_PAGE)
            else:
                # The real site redirects to the canonical shelf URL.
                self._send(302, "", "text/html; charset=utf-8",
                           {"Location": "/u/ivan/library"})
        elif path.startswith("/u/") and "/library" in path:
            if not self._authorised():
                self._send(200, LOGIN_PAGE)
            else:
                state = path.rsplit("/", 1)[-1]
                if state == "library":
                    state = "reading"
                page = (query.get("page") or ["1"])[0]
                if page not in ("", "1"):
                    self._send(200, library_page("none"))  # no more pages in the stub
                else:
                    self._send(200, library_page(state))
        elif path.startswith("/cover/"):
            # A tiny valid JPEG: the app only checks the magic bytes and caches the file.
            self._send(200, COVER_JPEG, "image/jpeg")
        elif path.startswith("/update/"):
            # Over-the-air update files (manifest, binary, signature) from a local dir.
            folder = os.environ.get("FAKE_UPDATE_DIR", "")
            name = path[len("/update/"):]
            if not folder or "/" in name or ".." in name:
                self._send(404, "not found", "text/plain; charset=utf-8")
            else:
                target = os.path.join(folder, name)
                if not os.path.exists(target):
                    self._send(404, "not found", "text/plain; charset=utf-8")
                else:
                    with open(target, "rb") as handle:
                        payload = handle.read()
                    if os.environ.get("FAKE_UPDATE_TAMPER") == "sig" and name.endswith(".sig") \
                            and payload:
                        payload = bytes([payload[0] ^ 0xFF]) + payload[1:]
                    kind = ("application/json; charset=utf-8" if name.endswith(".json")
                            else "application/octet-stream")
                    self._send(200, payload, kind)
        elif path == "/work/download":
            if not self._authorised():
                # The real site answers with a page instead of a file for anonymous users.
                self._send(200, LOGIN_PAGE)
                return
            work_id = (query.get("id") or [""])[0]
            if work_id == ONLINE_ONLY_WORK:
                # Same as the real site: 200 with an empty body when the author
                # disabled downloading (the app then asks the work page why).
                self._send(200, b"", "application/octet-stream")
                return
            self._send(200, FB2.encode("utf-8"), "application/x-fictionbook+xml",
                       {"Content-Disposition": 'attachment; filename="book.fb2"'})
        elif path.startswith("/work/"):
            if not self._authorised():
                self._send(200, LOGIN_PAGE)
            else:
                self._send(200, WORK_PAGE)
        elif path.startswith("/reader/") and path.endswith("/chapter"):
            if not self._authorised():
                self._send(200, json.dumps({"isSuccessful": False, "isWarning": False,
                                            "messages": ["Unauthorized"], "data": None}),
                           "application/json; charset=utf-8")
                return
            chapter_id = int((query.get("id") or ["0"])[0] or 0)
            text = READER_TEXT.get(chapter_id)
            if text is None:
                self._send(200, json.dumps({"isSuccessful": False, "isWarning": False,
                                            "messages": ["Paid"], "data": None}),
                           "application/json; charset=utf-8")
                return
            payload = json.dumps({"isSuccessful": True, "isWarning": False, "messages": None,
                                  "data": {"text": xor_chapter(text)}})
            # json.dumps escapes ASCII by default; keep the payload ASCII-only like the site.
            payload = payload.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(payload)))
            self.send_header("Reader-Secret", READER_SECRET)
            self.end_headers()
            self.wfile.write(payload)
        elif path.startswith("/reader/"):
            if not self._authorised():
                self._send(200, LOGIN_PAGE)
                return
            work_id = path.split("/")[2]
            online = work_id == ONLINE_ONLY_WORK
            self._send(200, reader_page(work_id,
                                        "Только онлайн" if online else "Наследник уровня ХI",
                                        "Иван Читатель"))
        else:
            self._send(404, "not found", "text/plain; charset=utf-8")

    def do_POST(self):
        parsed = urlparse(self.path)
        path = parsed.path
        length = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(length).decode("utf-8", "replace")
        form = parse_qs(body)
        if path == "/st/v1/reader/update-progress":
            # The site's stats service: the app reports where the reader stopped.
            self._send(200, json.dumps({"isSuccessful": True, "isWarning": False,
                                        "messages": [], "data": None}),
                       "application/json; charset=utf-8")
        elif path == "/work/updateLibrary":
            # The site's AJAX endpoint that changes the work's library state.
            token = self.headers.get("RequestVerificationToken") or ""
            try:
                payload = json.loads(body or "{}")
            except json.JSONDecodeError:
                payload = {}
            state = payload.get("state", "")
            ids = payload.get("ids") or []
            if not self._authorised() or not token:
                self._send(200, json.dumps({"isSuccessful": False, "isWarning": False,
                                            "messages": ["Требуется вход"], "data": None}),
                           "application/json; charset=utf-8")
                return
            for work_id in ids:
                STATES[str(work_id)] = state
                sys.stderr.write("STATE %s=%s\n" % (work_id, state))
            sys.stderr.flush()
            self._send(200, json.dumps({"isSuccessful": True, "isWarning": False,
                                        "messages": None, "data": None}),
                       "application/json; charset=utf-8")
        elif path == "/account/login":
            login = (form.get("Login") or [""])[0]
            password = (form.get("Password") or [""])[0]
            token = (form.get("__RequestVerificationToken") or [""])[0]
            if token != "fake-token-42":
                self._send(200, json.dumps({"isSuccessful": False, "isWarning": False,
                                            "messages": ["Проверочный токен не принят"],
                                            "data": None}), "application/json; charset=utf-8")
                return
            if not login or not password:
                self._send(200, json.dumps({"isSuccessful": False, "isWarning": False,
                                            "messages": ["Неверный логин или пароль."],
                                            "data": None}), "application/json; charset=utf-8")
                return
            self._send(200, json.dumps({"isSuccessful": True, "isWarning": False,
                                        "messages": [], "data": {"login": login}}),
                       "application/json; charset=utf-8",
                       {"Set-Cookie": "session=fake-ok; Path=/; HttpOnly"})
        else:
            self._send(404, "not found", "text/plain; charset=utf-8")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8099)
    args = ap.parse_args()
    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    print("LISTENING %d" % args.port, flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
