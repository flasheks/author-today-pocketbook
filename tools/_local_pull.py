#!/usr/bin/env python3
"""A downloaded book also pulls the site's position: offer to jump when it is ahead."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

# inverse mapping helper next to currentSiteChapterIndex
old = '''// author.today stores whatever it is told, even a step back, so only a position that is
// ahead of the site's is sent: opening a book or flipping back never rewinds the phone.'''
new = '''// The other direction: which local FB2 chapter corresponds to the site's chapter.
size_t localChapterForSite(size_t siteIndex) {
    if (g.rBook.chapters.empty()) return 0;
    if (siteIndex >= g.rSiteChapters.size()) return g.rBook.chapters.size() - 1;
    const std::string &title = g.rSiteChapters[siteIndex].title;
    if (!title.empty()) {
        for (size_t i = 0; i < g.rBook.chapters.size(); i++) {
            if (g.rBook.chapters[i].title == title) return i;
        }
    }
    if (g.rSiteChapters.size() <= 1) return 0;
    double share = (double)siteIndex / (double)(g.rSiteChapters.size() - 1);
    size_t index = (size_t)(share * (double)(g.rBook.chapters.size() - 1) + 0.5);
    if (index >= g.rBook.chapters.size()) index = g.rBook.chapters.size() - 1;
    return index;
}

// author.today stores whatever it is told, even a step back, so only a position that is
// ahead of the site's is sent: opening a book or flipping back never rewinds the phone.'''
if old not in text:
    raise SystemExit("site index anchor not found")
text = text.replace(old, new)

# link timer: offer the site's position when it is ahead
old = '''    appLog("progress link: " + std::to_string(g.rSiteChapters.size()) + " site chapters");
    reportReadingProgress();  // our position goes to the site right away
}'''
new = '''    appLog("progress link: " + std::to_string(g.rSiteChapters.size()) + " site chapters");

    // The site may be ahead (read on a phone): offer the same jump as the online reader.
    size_t siteChapter = site.startIndex();
    bool siteHasPosition = !site.startChapterId.empty();
    bool siteAhead = siteHasPosition &&
                     (siteChapter > currentSiteChapterIndex() ||
                      (siteChapter == currentSiteChapterIndex() &&
                       site.startProgress > readerChapterPercent() + 5.0));
    if (siteAhead) {
        char question[256];
        snprintf(question, sizeof(question),
                 "Вы читали на другом устройстве: глава %d из %d, %.0f%%.\\n"
                 "Перейти на это место?",
                 (int)siteChapter + 1, (int)g.rSiteChapters.size(), site.startProgress);
        int choice = DialogSynchro(ICON_QUESTION, "Продолжить чтение", question, "Перейти",
                                   "Остаться", nullptr);
        if (choice == 1) {
            size_t localIndex = localChapterForSite(siteChapter);
            if (loadReaderChapter(localIndex, site.startProgress)) {
                g.screen = SC_READER;
                refresh();
                appLog("reader: jumped to the site position in the local book");
                return;
            }
        }
    }
    reportReadingProgress();  // our position goes to the site when it is ahead
}'''
if old not in text:
    raise SystemExit("link tail not found")
text = text.replace(old, new)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("local book pull added")
