#!/usr/bin/env python3
"""Two-way progress sync: report from local FB2, throttled reports on page turns,
and push our position when it is ahead of the site's."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

# ---------------------------------------------------------------- state fields
old = '''    bool rLocal = false;              // reader shows a downloaded FB2, not the site
    std::vector<std::string> rLocalTexts;  // chapter texts of the local book
'''
new = '''    bool rLocal = false;              // reader shows a downloaded FB2, not the site
    std::vector<std::string> rLocalTexts;  // chapter texts of the local book
    std::vector<ReaderChapter> rSiteChapters;  // site chapters for a local book (sync)
    time_t lastProgressReport = 0;    // throttle for page-turn reports
'''
if old not in text:
    raise SystemExit("state field not found")
text = text.replace(old, new)

# ---------------------------------------------------------------- report function
old = '''void reportReadingProgress() {
    if (g.rBook.sessionId.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    double chapterPercent = readerChapterPercent();
    double workPercent = readerWorkPercent();
'''
new = '''// Percent of the *site* book when the local FB2 is read: the site's chapter lengths
// and the mapped chapter index are the only common ground.
double readerWorkPercentAgainst(const std::vector<ReaderChapter> &chapters, size_t index) {
    if (index >= chapters.size()) return 0;
    double total = 0;
    double before = 0;
    for (size_t i = 0; i < chapters.size(); i++) {
        double length = chapters[i].textLength > 0 ? (double)chapters[i].textLength : 1.0;
        total += length;
        if (i < index) before += length;
    }
    double current = chapters[index].textLength > 0 ? (double)chapters[index].textLength : 1.0;
    double percent = total > 0 ? (before + current * readerChapterPercent() / 100.0) / total * 100.0
                               : 0.0;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    return percent;
}

// A downloaded FB2 has no site chapter ids: the chapters are mapped to the site's list
// (fetched in the background when the book was opened) so the phone sees the position.
void reportLocalReadingProgress() {
    if (g.rSiteChapters.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    size_t siteIndex = reader::mapChapter(g.rBook.chapters, g.rChapter, g.rSiteChapters);
    double chapterPercent = readerChapterPercent();
    double workPercent = readerWorkPercentAgainst(g.rSiteChapters, siteIndex);
    if (g.ata.reportReadingProgress(g.rBook, g.rSiteChapters[siteIndex].id, chapterPercent,
                                    workPercent)) {
        appLog("reader progress (local book) -> site: chapter " + std::to_string(siteIndex + 1) +
               "/" + std::to_string(g.rSiteChapters.size()) + ", book " +
               std::to_string((int)workPercent) + "%");
    }
}

void reportReadingProgress() {
    if (g.rLocal) {
        reportLocalReadingProgress();
        return;
    }
    if (g.rBook.sessionId.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    double chapterPercent = readerChapterPercent();
    double workPercent = readerWorkPercent();
'''
if old not in text:
    raise SystemExit("report function not found")
text = text.replace(old, new)

# ---------------------------------------------------------------- throttle helper
old = '''// Fetches (or takes from the disk cache) one chapter and lays it out.'''
new = '''// Page turns report at most once every 30 seconds: the site gets the position while the
// book is still open, and a slow network never delays a page turn.
void maybeReportProgress() {
    time_t now = time(nullptr);
    if (g.lastProgressReport != 0 && now - g.lastProgressReport < 30) return;
    g.lastProgressReport = now;
    reportReadingProgress();
}

// Fetches (or takes from the disk cache) one chapter and lays it out.'''
if old not in text:
    raise SystemExit("loadReaderChapter anchor not found")
text = text.replace(old, new)

# ---------------------------------------------------------------- page turns
old = '''    if (g.rPage + 1 < g.rPages.size()) {
        g.rPage++;
        saveReadingPosition();
        refresh();
        return;
    }
'''
new = '''    if (g.rPage + 1 < g.rPages.size()) {
        g.rPage++;
        saveReadingPosition();
        maybeReportProgress();
        refresh();
        return;
    }
'''
if old not in text:
    raise SystemExit("next page not found")
text = text.replace(old, new)

old = '''    if (g.rPage > 0) {
        g.rPage--;
        saveReadingPosition();
        refresh();
        return;
    }
'''
new = '''    if (g.rPage > 0) {
        g.rPage--;
        saveReadingPosition();
        maybeReportProgress();
        refresh();
        return;
    }
'''
if old not in text:
    raise SystemExit("prev page not found")
text = text.replace(old, new)

# ---------------------------------------------------------------- link a local book
old = '''// Downloaded FB2: the built-in reader works on the local file (chapters come from the
// FB2 sections). EPUB and damaged files fall back to the stock reader.
void openLocalBook(const Work &work) {'''
new = '''// The site's chapter list for a local book: fetched after the first page is drawn, so
// opening a downloaded book stays instant. Also pushes the current position to the site.
void onLinkLocalBookTimer() {
    ClearTimer(onLinkLocalBookTimer);
    if (!g.rLocal || g.rBook.workId.empty()) return;
    if (!g.ata.hasCookies() || g.rSiteChapters.size() > 0) return;
    if (!ensureNetwork(false)) return;
    ReaderBook site;
    std::string err;
    if (!g.ata.fetchReaderBook(g.rBook.workId, site, err)) {
        appDebug("progress link: " + err);
        return;
    }
    g.rSiteChapters = site.chapters;
    if (!site.sessionId.empty()) g.rBook.sessionId = site.sessionId;
    if (!site.userId.empty()) g.rBook.userId = site.userId;
    appLog("progress link: " + std::to_string(g.rSiteChapters.size()) + " site chapters");
    reportReadingProgress();  // our position goes to the site right away
}

// Downloaded FB2: the built-in reader works on the local file (chapters come from the
// FB2 sections). EPUB and damaged files fall back to the stock reader.
void openLocalBook(const Work &work) {'''
if old not in text:
    raise SystemExit("openLocalBook anchor not found")
text = text.replace(old, new)

# openLocalBook: reset the link state and schedule the link
old = '''    g.rLocal = true;
    g.rLocalTexts = texts;
    g.rBook = book;
'''
new = '''    g.rLocal = true;
    g.rLocalTexts = texts;
    g.rSiteChapters.clear();
    g.rBook = book;
'''
if old not in text:
    raise SystemExit("local state reset not found")
text = text.replace(old, new)

old = '''    if (!loadReaderChapter(chapter, percent, pageHint, pageHintTotal)) return;
    g.screen = SC_READER;
    refresh();
}

void openReader(const Work &work) {'''
new = '''    if (!loadReaderChapter(chapter, percent, pageHint, pageHintTotal)) return;
    g.screen = SC_READER;
    refresh();
    SetWeakTimer("reader_link", onLinkLocalBookTimer, 300);
}

void openReader(const Work &work) {'''
if old not in text:
    raise SystemExit("openLocalBook tail not found")
text = text.replace(old, new)

# ---------------------------------------------------------------- push when local is ahead
old = '''    if (!loadReaderChapter(chapter, percent, pageHint, pageHintTotal)) return;
    g.screen = SC_READER;
    refresh();
}

// ---------------------------------------------------------------- reading status
'''
new = '''    if (!loadReaderChapter(chapter, percent, pageHint, pageHintTotal)) return;
    g.screen = SC_READER;
    refresh();

    // The site only knows what other devices told it: if our local position is further,
    // push it so the phone continues from here.
    if (serverHasPosition && !g.rLocal) {
        bool localAhead = chapter > serverChapter ||
                          (chapter == serverChapter && percent > serverPercent + 5.0);
        if (localAhead) {
            reportReadingProgress();
            appLog("reader: pushed the local position ahead of the site");
        }
    }
}

// ---------------------------------------------------------------- reading status
'''
if old not in text:
    raise SystemExit("openReader tail not found")
text = text.replace(old, new)

# forward declaration for the timer
old = '''void ensureCoversForPage();
ibitmap *coverBitmap(const std::string &id);'''
new = '''void ensureCoversForPage();
ibitmap *coverBitmap(const std::string &id);
void onLinkLocalBookTimer();'''
if old not in text:
    raise SystemExit("forward decls not found")
text = text.replace(old, new)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("two-way sync wired")
