#include "config.h"

#include <inkview.h>

#include "util.h"

namespace {
// FLASHDIR comes from inkview.h ("/mnt/ext1" on the device).
const char *kFallbackHome = "/tmp/author.today";
}

void Config::init() {
    std::string flash = FLASHDIR;
    if (flash.empty() || !util::makeDirs(flash)) flash = kFallbackHome;

    home = flash + "/system/author.today";
    if (!util::makeDirs(home)) {
        home = kFallbackHome;
        util::makeDirs(home);
    }

    books = flash + "/Books/AuthorToday";
    if (!util::makeDirs(books)) {
        books = home + "/books";
        util::makeDirs(books);
    }

    if (format.empty()) format = "fb2";
}

std::string Config::file(const std::string &name) const { return home + "/" + name; }

std::string Config::cookiesPath() const { return file("cookies.txt"); }
std::string Config::libraryCachePath() const { return file("library.tsv"); }
std::string Config::libraryHtmlPath() const { return file("library.html"); }
std::string Config::downloadedPath() const { return file("downloaded.tsv"); }
std::string Config::debugLogPath() const { return file("debug.log"); }

void Config::load() {
    std::string data;
    if (!util::readFile(file("config.ini"), data)) return;
    std::vector<std::string> lines = util::splitLines(data);
    for (size_t i = 0; i < lines.size(); i++) {
        size_t eq = lines[i].find('=');
        if (eq == std::string::npos) continue;
        std::string key = util::trim(lines[i].substr(0, eq));
        std::string value = util::trim(lines[i].substr(eq + 1));
        if (key == "login") login = value;
        else if (key == "format") format = value;
        else if (key == "lastSync") lastSync = value;
    }
    if (format != "fb2" && format != "epub") format = "fb2";
}

void Config::save() const {
    std::string data;
    data += "login=" + login + "\n";
    data += "format=" + format + "\n";
    data += "lastSync=" + lastSync + "\n";
    util::writeFile(file("config.ini"), data);
}
