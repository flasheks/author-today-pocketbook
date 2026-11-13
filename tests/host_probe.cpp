// Host-side probe: runs the real networking/parsing code against author.today.
//
// This is the "simulator" we do have: the SDK ships none for firmware 6.x, so the
// protocol layer is verified here on an ordinary Linux PC (x86), while the InkView
// UI is verified on the device.
//
// Build & run: bash scripts/test_host.sh
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "ata.h"
#include "config.h"
#include "http.h"
#include "util.h"

static int failures = 0;

static void check(bool ok, const std::string &what, const std::string &detail = "") {
    printf("%s %s%s%s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.empty() ? "" : "  -> ",
           detail.c_str());
    if (!ok) failures++;
}

int main(int argc, char **argv) {
    // `host_probe --parse page.html` checks the parser against a saved page.
    if (argc > 2 && std::string(argv[1]) == "--parse") {
        std::string html;
        if (!util::readFile(argv[2], html)) {
            printf("cannot read %s\n", argv[2]);
            return 2;
        }
        std::vector<Work> works;
        AuthorToday::parseLibraryHtml(html, works);
        int titled = 0, withAuthor = 0;
        for (size_t i = 0; i < works.size(); i++) {
            if (works[i].title != "Работа " + works[i].id) titled++;
            if (!works[i].author.empty()) withAuthor++;
        }
        printf("%s: %d bytes, %d works, %d titled, %d with author\n", argv[2], (int)html.size(),
               (int)works.size(), titled, withAuthor);
        for (size_t i = 0; i < works.size() && i < 5; i++)
            printf("  #%s | %s | %s\n", works[i].id.c_str(), works[i].title.c_str(),
                   works[i].author.c_str());
        bool layoutOk = !works.empty() && titled * 10 >= (int)works.size() * 8;
        printf("%s\n", layoutOk ? "PARSE OK" : "PARSE FAILED");
        return layoutOk ? 0 : 1;
    }

    const char *home = getenv("HOME");
    std::string dir = std::string(home ? home : "/tmp") + "/at-host-probe";
    std::string cleanup = "rm -rf \"" + dir + "\"";
    int cleanupRc = system(cleanup.c_str());
    (void)cleanupRc;

    Config cfg;
    cfg.init(dir);
    check(cfg.home == dir + "/system/author.today", "config home", cfg.home);
    check(util::fileExists(cfg.home), "state dir created");
    check(cfg.books.find("Books/AuthorToday") != std::string::npos, "books dir", cfg.books);

    AuthorToday ata;
    ata.setup(cfg);

    // 1. Anonymous library access must be rejected with a clear message.
    std::vector<Work> lib;
    std::string err;
    bool ok = ata.fetchLibrary(lib, err, true);
    check(!ok, "anonymous library rejected", err);
    check(err.find("войти") != std::string::npos, "anonymous library message", err);

    // 2. Login with a bogus password: token extraction + POST must work, and the
    //    error text has to come back non-empty (proves the whole flow reached the site).
    err.clear();
    bool logged = ata.login("probe-does-not-exist@example.com", "wrong-password-1", "", err);
    check(!logged, "bogus login rejected");
    check(err.find("Неверный логин или пароль") != std::string::npos ||
              err.find("лимит попыток") != std::string::npos,
          "site's own error message", err);

    // 3. Diagnostics screen probe ("Проверить сеть" button).
    std::string net = ata.netCheck();
    check(net.find("HTTP 200") != std::string::npos, "netcheck reaches the site", net);

    // 4. Parser against real site HTML (front page has plenty of /work/ links).
    Http http;
    http.configure(cfg.cookiesPath(), "");
    HttpResult page = http.get("https://author.today/");
    check(page.ok(), "front page fetched", "HTTP " + std::to_string(page.status));
    std::string dumpPath = cfg.home + "/front.html";
    util::writeFile(dumpPath, page.body);
    printf("     front page dumped to %s (%d bytes)\n", dumpPath.c_str(), (int)page.body.size());
    std::vector<Work> parsed;
    AuthorToday::parseLibraryHtml(page.body, parsed);
    printf("     parsed works from front page: %d\n", (int)parsed.size());
    check(parsed.size() > 10, "front page parser finds works", std::to_string(parsed.size()));
    // The front page is personalised and rotates, so the checks are statistical:
    // a work without its own title anchor simply keeps the "Работа <id>" fallback.
    bool idsOk = true;
    int titled = 0, withAuthor = 0;
    for (size_t i = 0; i < parsed.size(); i++) {
        if (parsed[i].id.empty()) idsOk = false;
        for (size_t k = 0; k < parsed[i].id.size(); k++)
            if (parsed[i].id[k] < '0' || parsed[i].id[k] > '9') idsOk = false;
        if (parsed[i].title != "Работа " + parsed[i].id) titled++;
        if (!parsed[i].author.empty()) withAuthor++;
    }
    printf("     titled: %d/%d, with author: %d/%d\n", titled, (int)parsed.size(), withAuthor,
           (int)parsed.size());
    check(idsOk, "all parsed ids are numeric");
    check(titled * 10 >= (int)parsed.size() * 8, ">=80% of works got real titles",
          std::to_string(titled) + "/" + std::to_string((int)parsed.size()));
    check(withAuthor * 2 >= (int)parsed.size(), ">=50% of works got authors",
          std::to_string(withAuthor) + "/" + std::to_string((int)parsed.size()));
    for (size_t i = 0; i < parsed.size() && i < 3; i++)
        printf("     sample: #%s | %s | %s\n", parsed[i].id.c_str(),
               parsed[i].title.substr(0, 40).c_str(), parsed[i].author.c_str());

    // 4. Download URL must match the site's own "Скачать" button.
    std::string url = AuthorToday::downloadUrl("675805", "fb2", "Без страха и упрёка - 8");
    check(url.find("/work/download?id=675805") != std::string::npos, "download url id", url);
    check(url.find("type=fb2") != std::string::npos, "download url format");
    check(url.find("trial=False") != std::string::npos, "download url trial flag");

    // 5. Anonymous download must not produce a fake "book" file.
    Work work;
    work.id = "503231";  // a free work, but downloads require a registered user
    work.title = "probe";
    std::string path;
    err.clear();
    bool got = ata.download(work, "fb2", path, err, nullptr);
    if (got) {
        std::string head;
        util::readFile(path, head);
        check(!head.empty() && head.find("<?xml") != std::string::npos, "anonymous download gave fb2",
              util::formatBytes((long long)head.size()));
    } else {
        check(!err.empty(), "anonymous download rejected with message", err);
    }

    // 6. Deterministic fixture: library-ish markup with two works.
    const std::string fixture =
        "<div class=\"book-row\"><a href=\"/work/111\">Первая книга</a>"
        "<a href=\"/u/author1\">Иван Автор</a></div>"
        "<div class=\"book-row\"><a href=\"/work/222\"><span>Вторая</span> книга</a>"
        "<a href=\"/u/author2\">Пётр Писатель</a></div>"
        "<a href=\"/work/111\">Первая книга</a>";
    std::vector<Work> fixtureWorks;
    AuthorToday::parseLibraryHtml(fixture, fixtureWorks);
    check(fixtureWorks.size() == 2, "fixture: duplicates dropped",
          std::to_string(fixtureWorks.size()));
    if (fixtureWorks.size() == 2) {
        check(fixtureWorks[0].id == "111" && fixtureWorks[0].title == "Первая книга",
              "fixture: first work", fixtureWorks[0].title);
        check(fixtureWorks[0].author == "Иван Автор", "fixture: first author",
              fixtureWorks[0].author);
        check(fixtureWorks[1].title == "Вторая книга", "fixture: nested markup title",
              fixtureWorks[1].title);
    }

    printf("\n%s (%d failure(s))\n", failures == 0 ? "ALL PROBE TESTS PASSED" : "PROBE FAILED",
           failures);
    return failures == 0 ? 0 : 1;
}
