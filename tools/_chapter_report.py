#!/usr/bin/env python3
"""Report the *new* chapter's position once a chapter change finished loading."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

pairs = [
    ('''    if (g.rChapter + 1 < g.rBook.chapters.size()) {
        reportReadingProgress();
        if (loadReaderChapter(g.rChapter + 1, 0)) {
            g.screen = SC_READER;
            refresh();
        }
        return;
    }''',
     '''    if (g.rChapter + 1 < g.rBook.chapters.size()) {
        reportReadingProgress();
        if (loadReaderChapter(g.rChapter + 1, 0)) {
            g.screen = SC_READER;
            maybeReportProgress();  // the new chapter is what the site should remember
            refresh();
        }
        return;
    }'''),
    ('''    if (g.rChapter > 0) {
        reportReadingProgress();
        if (loadReaderChapter(g.rChapter - 1, 100)) {  // last page of that chapter
            g.screen = SC_READER;
            refresh();
        }
        return;
    }''',
     '''    if (g.rChapter > 0) {
        reportReadingProgress();
        if (loadReaderChapter(g.rChapter - 1, 100)) {  // last page of that chapter
            g.screen = SC_READER;
            maybeReportProgress();
            refresh();
        }
        return;
    }'''),
]

for old, new in pairs:
    if old not in text:
        raise SystemExit("pattern not found: " + old.splitlines()[0])
    text = text.replace(old, new)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("chapter-change report applied")
