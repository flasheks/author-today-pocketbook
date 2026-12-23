#include "config.h"

#include <cstdlib>

#include "util.h"

namespace {
const char *kFallbackHome = "/tmp/author.today";
const char *kFallbackFlash = "/tmp";
}

void Config::init(const std::string &flashDir) {
    std::string flash = flashDir;
    if (flash.empty() || !util::makeDirs(flash)) {
        const char *env = getenv("HOME");
        flash = env && util::makeDirs(env) ? env : kFallbackFlash;
        util::makeDirs(flash);
    }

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

    // Cached chapters live here; create it up front so a cache write never fails.
    util::makeDirs(chaptersDir());
    util::makeDirs(coversDir());
    util::makeDirs(infoDir());

    if (format != "fb2" && format != "epub") format = "fb2";
    if (readerFontSize < 28 || readerFontSize > 80) readerFontSize = 44;
    if (readerLineSpacing < 100 || readerLineSpacing > 200) readerLineSpacing = 120;
}

std::string Config::file(const std::string &name) const { return home + "/" + name; }

std::string Config::cookiesPath() const { return file("cookies.txt"); }
std::string Config::libraryCachePath(const std::string &state) const {
    if (state.empty() || state == "reading") return file("library.tsv");
    return file("library-" + state + ".tsv");
}
std::string Config::libraryHtmlPath() const { return file("library.html"); }
std::string Config::downloadedPath() const { return file("downloaded.tsv"); }
std::string Config::debugLogPath() const { return file("debug.log"); }
std::string Config::readingPath() const { return file("reading.tsv"); }
std::string Config::statusAskedPath() const { return file("status-asked.tsv"); }
std::string Config::coversDir() const { return home + "/covers"; }
std::string Config::coverPath(const std::string &workId) const {
    return coversDir() + "/" + workId + ".jpg";
}
std::string Config::infoDir() const { return home + "/info"; }
std::string Config::infoPath(const std::string &workId) const {
    return infoDir() + "/" + workId + ".txt";
}
std::string Config::chaptersDir() const { return home + "/chapters"; }
std::string Config::chapterPath(const std::string &workId, const std::string &chapterId) const {
    return chaptersDir() + "/" + workId + "-" + chapterId + ".txt";
}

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
        else if (key == "libraryState" && !value.empty()) libraryState = value;
        else if (key == "libraryBase") libraryBase = value;
        else if (key == "libraryGrid") libraryGrid = (value == "1" || value == "true");
        else if (key == "localReader") localReader = value;
        else if (key == "lastUpdateCheck") lastUpdateCheck = value;
        else if (key == "readerFontFace") readerFontFace = value;
        else if (key == "readerFontSize") readerFontSize = atoi(value.c_str());
        else if (key == "readerLineSpacing") readerLineSpacing = atoi(value.c_str());
    }
    if (format != "fb2" && format != "epub") format = "fb2";
    if (readerFontSize < 28 || readerFontSize > 80) readerFontSize = 44;
    if (readerLineSpacing < 100 || readerLineSpacing > 200) readerLineSpacing = 120;
}

void Config::save() const {
    std::string data;
    data += "login=" + login + "\n";
    data += "format=" + format + "\n";
    data += "lastSync=" + lastSync + "\n";
    data += "libraryState=" + libraryState + "\n";
    data += "libraryBase=" + libraryBase + "\n";
    data += "libraryGrid=" + std::string(libraryGrid ? "1" : "0") + "\n";
    data += "localReader=" + localReader + "\n";
    data += "lastUpdateCheck=" + lastUpdateCheck + "\n";
    data += "readerFontFace=" + readerFontFace + "\n";
    data += "readerFontSize=" + std::to_string(readerFontSize) + "\n";
    data += "readerLineSpacing=" + std::to_string(readerLineSpacing) + "\n";
    util::writeFile(file("config.ini"), data);
}
