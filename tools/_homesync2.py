#!/usr/bin/env python3
"""Home card sync: fetch the site's reading shelf, compare positions, switch the card."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

anchor = '''void drawContinueCard(int x, int y, int w, int h, const Work &work, const SavedPosition &saved) {'''
add = '''// Reads the site's position for a work as a SavedPosition (chapter index/count, chapter
// percent, book percent). False when the site has no position for it.
bool fetchSitePosition(const std::string &workId, SavedPosition &sitePos) {
    ReaderBook site;
    std::string err;
    if (!g.ata.fetchReaderBook(workId, site, err)) return false;
    if (site.startChapterId.empty() || site.chapters.empty()) return false;
    size_t index = site.startIndex();
    if (index >= site.chapters.size()) index = site.chapters.size() - 1;
    double chapterPercent = site.startProgress;
    if (chapterPercent < 0) chapterPercent = 0;
    if (chapterPercent > 100) chapterPercent = 100;

    double total = 0;
    double before = 0;
    for (size_t i = 0; i < site.chapters.size(); i++) {
        double length = site.chapters[i].textLength > 0 ? (double)site.chapters[i].textLength : 1.0;
        total += length;
        if (i < index) before += length;
    }
    double current = site.chapters[index].textLength > 0 ? (double)site.chapters[index].textLength
                                                         : 1.0;
    double bookPercent = total > 0 ? (before + current * chapterPercent / 100.0) / total * 100.0
                                   : 0.0;

    sitePos = SavedPosition();
    sitePos.chapterId = site.startChapterId;
    sitePos.chapterIndex = (int)index;
    sitePos.chapterCount = (int)site.chapters.size();
    sitePos.percent = chapterPercent;
    sitePos.bookPercent = bookPercent;
    sitePos.chapterTitle = site.chapters[index].title;
    return true;
}

// The site is further than what this device remembers for that work.
bool siteAheadOfLocal(const std::string &workId, const SavedPosition &sitePos,
                      SavedPosition &local) {
    if (!loadReadingPosition(workId, local)) return true;  // never read here
    if (sitePos.chapterIndex > local.chapterIndex) return true;
    if (sitePos.chapterIndex < local.chapterIndex) return false;
    return sitePos.percent > local.percent + 5.0;
}

// Another device may have moved to another book: ask the site for the "reading" shelf and
// take the first work whose site position is ahead of this device's. Runs in the
// background after the home screen is drawn; silently skipped without network.
void syncHomeFromSite() {
    if (!g.ata.hasCookies()) return;
    if (!ensureNetwork(false)) return;
    g.homeSyncAt = time(nullptr);

    std::vector<Work> shelf;
    std::string err;
    if (!g.ata.fetchLibrary(shelf, err, true, "reading")) {
        appDebug("home sync: shelf fetch failed: " + err);
        return;
    }
    int checked = 0;
    for (size_t i = 0; i < shelf.size() && checked < 3; i++) {
        SavedPosition sitePos;
        if (!fetchSitePosition(shelf[i].id, sitePos)) continue;
        checked++;
        SavedPosition local;
        if (!siteAheadOfLocal(shelf[i].id, sitePos, local)) continue;

        sitePos.workTitle = shelf[i].title;
        sitePos.author = shelf[i].author;
        g.homeSiteWork = shelf[i];
        g.homeSiteSaved = sitePos;
        g.homeSiteCardValid = true;
        appLog("home sync: #" + shelf[i].id + " ahead on the site (chapter " +
               std::to_string(sitePos.chapterIndex + 1) + "/" +
               std::to_string(sitePos.chapterCount) + ", " +
               std::to_string((int)sitePos.bookPercent) + "%)");
        if (g.screen == SC_HOME) refresh();
        return;
    }
    appDebug("home sync: nothing ahead on the site");
    if (g.homeSiteCardValid) {
        g.homeSiteCardValid = false;
        if (g.screen == SC_HOME) refresh();
    }
}

void onHomeSyncTimer() {
    ClearTimer(onHomeSyncTimer);
    if (g.screen != SC_HOME) return;
    if (g.homeSyncAt != 0 && time(nullptr) - g.homeSyncAt < 45) return;
    syncHomeFromSite();
}

void drawContinueCard(int x, int y, int w, int h, const Work &work, const SavedPosition &saved) {'''
if anchor not in text:
    raise SystemExit("drawContinueCard anchor not found")
text = text.replace(anchor, add, 1)

old = '''void ensureCoversForPage();
ibitmap *coverBitmap(const std::string &id);
void onLinkLocalBookTimer();'''
new = '''void ensureCoversForPage();
ibitmap *coverBitmap(const std::string &id);
void onLinkLocalBookTimer();
void onHomeSyncTimer();'''
if old not in text:
    raise SystemExit("forward decl block not found")
text = text.replace(old, new)

old = '''            g.gridMode = g.cfg.libraryGrid;
'''
new = '''            g.gridMode = g.cfg.libraryGrid;
            SetWeakTimer("home_sync", onHomeSyncTimer, 1200);
'''
if old not in text:
    raise SystemExit("init anchor not found")
text = text.replace(old, new, 1)

old = '''        case A_TO_HOME:
            g.settingsFromReader = false;
            g.screen = SC_HOME;
            refresh();
            break;
'''
new = '''        case A_TO_HOME:
            g.settingsFromReader = false;
            g.screen = SC_HOME;
            refresh();
            SetWeakTimer("home_sync", onHomeSyncTimer, 300);
            break;
'''
if old not in text:
    raise SystemExit("A_TO_HOME block not found")
text = text.replace(old, new, 1)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("home sync added")
