#!/usr/bin/env python3
"""Only push progress that is ahead of the site's, so opening a book never rewinds it."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

# ---- state: last known site position
old = '''    std::vector<ReaderChapter> rSiteChapters;  // site chapters for a local book (sync)
    time_t lastProgressReport = 0;    // throttle for page-turn reports
'''
new = '''    std::vector<ReaderChapter> rSiteChapters;  // site chapters for a local book (sync)
    time_t lastProgressReport = 0;    // throttle for page-turn reports
    // Last position the site is known to have (from its reader page or our last push).
    bool sitePositionKnown = false;
    size_t siteChapterIndex = 0;
    double siteChapterPercent = 0;
'''
if old not in text:
    raise SystemExit("state fields not found")
text = text.replace(old, new)

# ---- helpers + ahead check, replacing the local report helper
old = '''// A downloaded FB2 has no site chapter ids: the chapters are mapped to the site's list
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
'''
new = '''// Which chapter of the site's list the reader is in right now.
size_t currentSiteChapterIndex() {
    if (g.rLocal) {
        if (g.rSiteChapters.empty()) return 0;
        return reader::mapChapter(g.rBook.chapters, g.rChapter, g.rSiteChapters);
    }
    return g.rChapter;
}

// author.today stores whatever it is told, even a step back, so only a position that is
// ahead of the site's is sent: opening a book or flipping back never rewinds the phone.
bool positionAheadOfSite() {
    if (!g.sitePositionKnown) return true;
    size_t here = currentSiteChapterIndex();
    if (here > g.siteChapterIndex) return true;
    if (here < g.siteChapterIndex) return false;
    return readerChapterPercent() > g.siteChapterPercent + 1.0;
}

void noteSitePosition(size_t chapter, double percent) {
    g.sitePositionKnown = true;
    g.siteChapterIndex = chapter;
    g.siteChapterPercent = percent;
}

// A downloaded FB2 has no site chapter ids: the chapters are mapped to the site's list
// (fetched in the background when the book was opened) so the phone sees the position.
void reportLocalReadingProgress() {
    if (g.rSiteChapters.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    if (!positionAheadOfSite()) return;
    size_t siteIndex = reader::mapChapter(g.rBook.chapters, g.rChapter, g.rSiteChapters);
    double chapterPercent = readerChapterPercent();
    double workPercent = readerWorkPercentAgainst(g.rSiteChapters, siteIndex);
    if (g.ata.reportReadingProgress(g.rBook, g.rSiteChapters[siteIndex].id, chapterPercent,
                                    workPercent)) {
        noteSitePosition(siteIndex, chapterPercent);
        appLog("reader progress (local book) -> site: chapter " + std::to_string(siteIndex + 1) +
               "/" + std::to_string(g.rSiteChapters.size()) + ", book " +
               std::to_string((int)workPercent) + "%");
    }
}
'''
if old not in text:
    raise SystemExit("local report block not found")
text = text.replace(old, new)

# ---- online report honours the same rule
old = '''    if (g.rBook.sessionId.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    double chapterPercent = readerChapterPercent();
    double workPercent = readerWorkPercent();
    if (g.ata.reportReadingProgress(g.rBook, g.rBook.chapters[g.rChapter].id, chapterPercent,
                                    workPercent)) {
        appDebug("reader: progress reported");
    }
}
'''
new = '''    if (g.rBook.sessionId.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    if (!positionAheadOfSite()) return;
    double chapterPercent = readerChapterPercent();
    double workPercent = readerWorkPercent();
    if (g.ata.reportReadingProgress(g.rBook, g.rBook.chapters[g.rChapter].id, chapterPercent,
                                    workPercent)) {
        noteSitePosition(g.rChapter, chapterPercent);
        appDebug("reader: progress reported");
    }
}
'''
if old not in text:
    raise SystemExit("online report block not found")
text = text.replace(old, new)

# ---- openReader: remember what the site has
old = '''    bool serverHasPosition =
        !g.rBook.startChapterId.empty() && (serverPercent > 1.0 || serverChapter > 0);
'''
new = '''    bool serverHasPosition =
        !g.rBook.startChapterId.empty() && (serverPercent > 1.0 || serverChapter > 0);
    g.sitePositionKnown = serverHasPosition;
    g.siteChapterIndex = serverChapter;
    g.siteChapterPercent = serverPercent;
'''
if old not in text:
    raise SystemExit("server position block not found")
text = text.replace(old, new)

# ---- link timer: remember the site position before deciding to push
old = '''    g.rSiteChapters = site.chapters;
    if (!site.sessionId.empty()) g.rBook.sessionId = site.sessionId;
    if (!site.userId.empty()) g.rBook.userId = site.userId;
'''
new = '''    g.rSiteChapters = site.chapters;
    if (!site.sessionId.empty()) g.rBook.sessionId = site.sessionId;
    if (!site.userId.empty()) g.rBook.userId = site.userId;
    if (!site.startChapterId.empty()) {
        noteSitePosition(site.startIndex(), site.startProgress);
    }
'''
if old not in text:
    raise SystemExit("link block not found")
text = text.replace(old, new)

# ---- openLocalBook: reset the known position
old = '''    g.rLocal = true;
    g.rLocalTexts = texts;
    g.rSiteChapters.clear();
'''
new = '''    g.rLocal = true;
    g.rLocalTexts = texts;
    g.rSiteChapters.clear();
    g.sitePositionKnown = false;
'''
if old not in text:
    raise SystemExit("local reset block not found")
text = text.replace(old, new)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("ahead-only sync wired")
