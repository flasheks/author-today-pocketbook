#!/usr/bin/env python3
"""Fake author.today for end-to-end runs in the qemu simulator.

Implements just enough of the real protocol (see docs/author-today-api.md):
  GET  /                       -> 200 "ok"            (diagnostics net check)
  GET  /account/login          -> HTML with CSRF token
  POST /account/login          -> JSON {"isSuccessful": true} + session cookie
  GET  /home/library           -> book card markup (requires the cookie)
  GET  /work/download?...      -> FB2 file (requires the cookie)

Usage: python3 tests/stub/fake_server.py --port 8099
"""

import argparse
import json
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

FB2 = (
    '<?xml version="1.0" encoding="utf-8"?>\n'
    '<FictionBook xmlns="http://www.gribuser.ru/xml/fictionbook/2.0">'
    "<description><title-info><book-title>Наследник уровня ХI</book-title>"
    "<author><first-name>Андрей</first-name><last-name>Еслер</last-name></author>"
    "</title-info></description>"
    "<body><section><p>Проверочный текст из локального двойника author.today.</p>"
    "</section></body></FictionBook>\n"
)

LOGIN_PAGE = """<!DOCTYPE html><html><head><title>Вход</title></head><body>
<form id="loginForm" action="/account/login" method="POST">
  <input name="__RequestVerificationToken" type="hidden" value="fake-token-42" />
  <input type="text" name="Login" />
  <input type="password" name="Password" />
  <input name="RememberMe" type="hidden" value="True" />
  <button type="submit">Войти</button>
</form></body></html>"""

LIBRARY_PAGE = """<!DOCTYPE html><html><head><title>Моя библиотека</title></head><body>
<a href="/account/logout">Выйти</a>
<div class="book-row">
  <div class="bookcard">
    <div class="book-cover"><a data-pjax href="/work/2001" class="book-cover-content">
      <noindex><div class="ribbon"><span>Эксклюзив</span></div></noindex></a></div>
    <div class="bookcard-footer">
      <div class="bookcard-title"><noindex><a href="/work/2001">Наследник уровня ХI</a></noindex></div>
      <div class="bookcard-authors"><noindex><a href="/u/aesler/works">Андрей Еслер</a>,
        <a href="/u/siriusdrejk/works">Сириус Дрейк</a></noindex></div>
    </div>
  </div>
  <div class="bookcard">
    <div class="book-cover"><a href="/work/2002" class="book-cover-content"></a></div>
    <div class="bookcard-footer">
      <div class="bookcard-title"><noindex><a href="/work/2002">Другая жизнь Ромы Гончарова 7</a></noindex></div>
      <div class="bookcard-authors"><noindex><a href="/u/nejtrino/works">Поток Нейтрино</a></noindex></div>
    </div>
  </div>
</div></body></html>"""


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
        path = urlparse(self.path).path
        if path == "/":
            self._send(200, "ok", "text/plain; charset=utf-8")
        elif path == "/account/login":
            self._send(200, LOGIN_PAGE)
        elif path == "/home/library":
            if not self._authorised():
                self._send(200, LOGIN_PAGE)
            else:
                self._send(200, LIBRARY_PAGE)
        elif path == "/work/download":
            if not self._authorised():
                # The real site answers with a page instead of a file for anonymous users.
                self._send(200, LOGIN_PAGE)
            else:
                self._send(200, FB2.encode("utf-8"), "application/x-fictionbook+xml",
                           {"Content-Disposition": 'attachment; filename="book.fb2"'})
        else:
            self._send(404, "not found", "text/plain; charset=utf-8")

    def do_POST(self):
        path = urlparse(self.path).path
        length = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(length).decode("utf-8", "replace")
        form = parse_qs(body)
        if path == "/account/login":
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
