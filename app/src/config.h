// Application paths and small persistent settings.
#pragma once

#include <string>

struct Config {
    std::string home;    // our own state dir, e.g. /mnt/ext1/system/author.today
    std::string books;   // where downloaded books are stored
    std::string login;   // remembered e-mail/login (password is never stored)
    std::string format;  // fb2 | epub
    std::string lastSync;

    void init();
    void load();
    void save() const;

    std::string file(const std::string &name) const;
    std::string cookiesPath() const;
    std::string libraryCachePath() const;
    std::string libraryHtmlPath() const;
    std::string downloadedPath() const;
    std::string debugLogPath() const;
};
