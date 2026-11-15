#!/usr/bin/env python3
"""Rewrite the fake site's library part: shelves by path, redirect, 3 works."""
import re
import sys

path = "/mnt/d/ProgLang/pocketbook/tests/stub/fake_server.py"
src = open(path, encoding="utf-8").read()

start = src.find("LIBRARY_TEMPLATE = ")
end = src.find("# ---- online reader")
if start < 0 or end < 0 or end < start:
    sys.exit("markers not found")

new_block = '''# The same markup the real site serves to the app's PocketBook user agent: the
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
        if STATES.get(str(work_id), "reading") != state:
            continue
        cards.append(
            '<div class="workcard no-status" data-work-id="%d" '
            'data-work=\\'{"id":%d,"state":"%s","isLiked":false,"marks":[],"format":"EBook"}\\'>'
            '<div class="work-cover-wrapper"><div class="work-cover"><div class="work-cover-content">'
            '<img src="cover-%d.jpg" alt="" class="cover-image ebook-cover-image" /></div></div></div>'
            "<div class=\\"workcard-title\\">%s</div>"
            "<div class=\\"workcard-authors\\">%s</div></div>"
            % (work_id, work_id, STATES.get(str(work_id), "reading"), work_id, title, author)
        )
    return LIBRARY_HEAD + "\\n".join(cards) + LIBRARY_TAIL


# Library states the fake site knows about; work/updateLibrary changes them.
STATES = {str(w[0]): w[3] for w in WORKS}


'''

src = src[:start] + new_block + src[end:]
open(path, "w", encoding="utf-8").write(src)
print("library block rewritten")
