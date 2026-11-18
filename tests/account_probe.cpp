// Account probe: the app's own login -> session -> library path against the real
// author.today, with real credentials.
//
// Credentials are read from a file (default: ./info in the repo root) or from the
// AT_LOGIN / AT_PASS environment variables, never from the command line. The file
// format is two lines:
//
//     e-mail@example.com
//     password
//
// Build & run: bash scripts/test_account.sh   (see that script for the file)
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "ata.h"
#include "config.h"
#include "util.h"

static int failures = 0;

static void check(bool ok, const std::string &what, const std::string &detail = "") {
    printf("%s %s%s%s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.empty() ? "" : "  -> ",
           detail.c_str());
    if (!ok) failures++;
}

// Reads "<login>\n<password>" and strips CR/LF and surrounding spaces.
static bool readCredentials(const char *path, std::string &login, std::string &password) {
    std::string data;
    if (!util::readFile(path, data)) return false;
    std::vector<std::string> lines = util::splitLines(data);
    for (size_t i = 0; i < lines.size(); i++) {
        lines[i] = util::trim(lines[i]);
        if (lines[i].empty()) continue;
        if (login.empty()) login = lines[i];
        else if (password.empty()) password = lines[i];
    }
    return !login.empty() && !password.empty();
}

int main(int argc, char **argv) {
    std::string login;
    std::string password;
    const char *envLogin = getenv("AT_LOGIN");
    const char *envPass = getenv("AT_PASS");
    if (envLogin && envPass && envLogin[0] && envPass[0]) {
        login = envLogin;
        password = envPass;
    } else if (!readCredentials(argc > 1 ? argv[1] : "info", login, password)) {
        printf("no credentials: pass the file path or set AT_LOGIN/AT_PASS\n");
        return 2;
    }

    std::string dir = std::string(getenv("HOME") ? getenv("HOME") : "/tmp") + "/at-account-probe";
    std::string cleanup = "rm -rf \"" + dir + "\"";
    if (system(cleanup.c_str()) != 0) return 3;

    Config cfg;
    cfg.init(dir);
    AuthorToday ata;
    ata.setup(cfg);
    check(!ata.hasCookies(), "fresh install: no session");

    std::string err;
    bool ok = ata.login(login, password, "", err);
    check(ok, "login with the real account", err);
    if (!ok) return 1;

    check(ata.hasCookies(), "session remembered right after login");
    check(util::fileExists(cfg.cookiesPath()), "cookies.txt written while the app is running",
          cfg.cookiesPath());

    std::string name;
    check(ata.checkSession(name), "checkSession sees the session");
    check(!name.empty(), "user name parsed from the page title", name);

    std::vector<Work> works;
    err.clear();
    ok = ata.fetchLibrary(works, err, true);
    check(ok, "library fetched", err);
    check(!works.empty(), "library is not empty", std::to_string(works.size()));
    check(util::fileExists(cfg.libraryHtmlPath()), "library.html saved for debugging");

    for (size_t i = 0; i < works.size() && i < 5; i++) {
        printf("     #%s | %s | %s\n", works[i].id.c_str(), works[i].title.c_str(),
               works[i].author.c_str());
    }
    bool titled = !works.empty();
    for (size_t i = 0; i < works.size(); i++) {
        if (works[i].title.empty() || works[i].title == "Работа " + works[i].id) titled = false;
    }
    check(titled, "every work has a real title");

    // Second "app start": new objects, same state dir -> the session is reused.
    Config cfg2;
    cfg2.init(dir);
    cfg2.load();
    AuthorToday ata2;
    ata2.setup(cfg2);
    check(ata2.hasCookies(), "new app start: cookie jar found on disk");
    std::string name2;
    check(ata2.checkSession(name2), "new app start: session still valid", name2);
    std::vector<Work> works2;
    std::string err2;
    check(ata2.fetchLibrary(works2, err2, true), "new app start: library fetched", err2);
    check(works2.size() == works.size(), "same number of works",
          std::to_string(works2.size()) + " vs " + std::to_string(works.size()));

    // Shelves: the finished shelf is a separate page (/u/<login>/library/finished).
    std::vector<Work> finished;
    std::string shelfErr;
    bool shelfOk = ata2.fetchLibrary(finished, shelfErr, true, "finished");
    check(shelfOk, "finished shelf fetched", shelfErr);
    check(!finished.empty(), "finished shelf has works", std::to_string(finished.size()));
    bool shelfStatesOk = true;
    for (size_t i = 0; i < finished.size(); i++) {
        if (finished[i].state != "finished" && finished[i].state != "reading") {
            // The site may keep a work on both shelves; anything else is suspicious.
            if (finished[i].state != "saved" && finished[i].state != "disliked") {
                shelfStatesOk = false;
            }
        }
        if (finished[i].title.empty()) shelfStatesOk = false;
    }
    check(shelfStatesOk, "finished shelf: titles and states parsed");
    // "All works" shelf: 30 works per page, so paging must be used.
    std::vector<Work> allWorks;
    std::string allErr;
    check(ata2.fetchLibrary(allWorks, allErr, true, "all"), "all-works shelf fetched", allErr);
    check(!allWorks.empty(), "all-works shelf has works", std::to_string(allWorks.size()));
    check(allWorks.size() > 30, "all-works shelf loads more than one page",
          std::to_string(allWorks.size()));

    std::vector<Work> back;
    std::string backErr;
    check(ata2.fetchLibrary(back, backErr, true, "reading"), "reading shelf fetched again",
          backErr);
    check(!back.empty(), "reading shelf is not empty after switching",
          std::to_string(back.size()));

    // Online reader: the site's reader page and one chapter of a library work. A
    // work that the account cannot read online is not an error (subscription books
    // and unpurchased works are refused), but a decoded chapter must not be empty.
    if (!works2.empty()) {
        ReaderBook book;
        std::string readerErr;
        if (!ata2.fetchReaderBook(works2[0].id, book, readerErr)) {
            printf("WARN reader page for #%s: %s\n", works2[0].id.c_str(), readerErr.c_str());
        } else {
            check(!book.chapters.empty(), "reader: chapter list", 
                  std::to_string(book.chapters.size()) + " chapters");
            printf("     site position: chapter %s, %.2f%% of it, session %s\n",
                   book.startChapterId.c_str(), book.startProgress,
                   book.sessionId.empty() ? "(none)" : book.sessionId.c_str());
            if (book.sessionId.empty()) {
                printf("WARN no sessionId: the app could not report the position back\n");
            }
            std::string chapterText;
            if (!ata2.fetchReaderChapter(book, book.chapters[0].id, chapterText, readerErr)) {
                printf("WARN chapter for #%s: %s\n", works2[0].id.c_str(), readerErr.c_str());
            } else {
                check(chapterText.size() > 200, "reader: chapter text decoded",
                      util::formatBytes((long long)chapterText.size()));
            }
        }
    }

    printf("\n%s (%d failure(s))\n", failures == 0 ? "ACCOUNT PROBE OK" : "ACCOUNT PROBE FAILED",
           failures);
    return failures == 0 ? 0 : 1;
}
