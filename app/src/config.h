// Application paths and small persistent settings.
#pragma once

#include <string>

struct Config {
    std::string home;    // our own state dir, e.g. /mnt/ext1/system/author.today
    std::string books;   // where downloaded books are stored
    std::string login;   // remembered e-mail/login (password is never stored)
    std::string format;  // fb2 | epub
    std::string readerFontFace;  // font family for the reader text ("" = default)
    int readerFontSize = 44;     // pt, reader body text
    int readerLineSpacing = 120; // percent of the font size (120 = 1.2 em)
    std::string lastSync;
    // Library shelf the user looks at ("reading" by default) and the canonical
    // shelf URL learned from the site, e.g. "/u/id30681446/library".
    std::string libraryState = "reading";
    std::string libraryBase;
    bool libraryGrid = false;  // library shows covers in a grid instead of rows
    std::string localReader = "ask";  // downloaded books: ask / builtin / stock
    std::string lastUpdateCheck;  // YYYY-MM-DD of the last over-the-air check

    // flashDir is the reader's user partition (FLASHDIR from inkview.h, "/mnt/ext1").
    // Passing it explicitly keeps this module testable on a normal PC.
    void init(const std::string &flashDir);
    void load();
    void save() const;

    std::string file(const std::string &name) const;
    std::string cookiesPath() const;
    // One cache file per shelf; the reading shelf keeps the historical name.
    std::string libraryCachePath(const std::string &state = "reading") const;
    std::string libraryHtmlPath() const;
    std::string downloadedPath() const;
    std::string debugLogPath() const;
    // Online reading: last position per work, and cached chapter text.
    std::string readingPath() const;
    std::string chaptersDir() const;
    std::string chapterPath(const std::string &workId, const std::string &chapterId) const;
    // Works we already offered the "mark as read" dialog for.
    std::string statusAskedPath() const;
    // Book covers (downloaded JPEGs) and the app logo shipped in our lib dir.
    std::string coversDir() const;
    std::string coverPath(const std::string &workId) const;
    // Work pages: cycle and annotation, one small text file per work.
    std::string infoDir() const;
    std::string infoPath(const std::string &workId) const;
};
