// Offline tests: paging math and the "download landed on the device" logic.
// No network, no InkView. Build & run: bash scripts/test_offline.sh
#include <cstdio>
#include <cstdlib>
#include <string>

#include "../app/src/ata.h"
#include "../app/src/config.h"
#include "../app/src/paging.h"
#include "../app/src/util.h"

static int failures = 0;

static void check(bool ok, const std::string &what, const std::string &detail = "") {
    printf("%s %s%s%s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.empty() ? "" : "  -> ",
           detail.c_str());
    if (!ok) failures++;
}

static bool endsWith(const std::string &s, const std::string &suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

static const char *kFb2 =
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
    "<FictionBook xmlns=\"http://www.gribuser.ru/xml/fictionbook/2.0\">"
    "<description><title-info><book-title>Тест</book-title></title-info></description>"
    "<body><section><p>Текст книги.</p></section></body></FictionBook>\n";

int main() {
    // ---- library parsing: desktop and mobile layouts -----------------------
    const std::string desktop =
        "<div class=\"bookcard\"><div class=\"book-cover\">"
        "<a data-pjax href=\"/work/682610\" class=\"book-cover-content \">"
        "<noindex><div class=\"ribbon\"><span>Эксклюзив</span></div></noindex></a></div>"
        "<div class=\"bookcard-footer\"><div class=\"bookcard-title\">"
        "<noindex><a href=\"/work/682610\">Наследник уровня ХI</a></noindex></div>"
        "<div class=\"bookcard-authors\"><noindex><a href=\"/u/aesler/works\">Андрей Еслер</a>, "
        "<a href=\"/u/siriusdrejk/works\">Сириус Дрейк</a></noindex></div></div></div>";

    std::vector<Work> dw;
    AuthorToday::parseLibraryHtml(desktop, dw);
    check(dw.size() == 1, "desktop: one work", std::to_string(dw.size()));
    if (!dw.empty()) {
        check(dw[0].id == "682610", "desktop: id", dw[0].id);
        check(dw[0].title == "Наследник уровня ХI", "desktop: title from anchor", dw[0].title);
        check(dw[0].author == "Андрей Еслер, Сириус Дрейк", "desktop: two authors", dw[0].author);
    }

    const std::string mobile =
        "<div class=\"workcard\"><div class=\"work-cover\">"
        "<a href=\"/work/501\" class=\"work-cover-content\">"
        "<img alt=\"Обложка Мобильная книга\"></a></div>"
        "<noindex><div class=\"workcard-title\">Мобильная книга</div></noindex>"
        "<noindex><div class=\"workcard-authors\">Иван Автор, Пётр Писатель</div></noindex></div>"
        "<div class=\"workcard\"><div class=\"work-cover\">"
        "<a href=\"/work/502\" class=\"work-cover-content\">"
        "<img alt=\"Обложка Только из alt\"></a></div>"
        "<div class=\"workcard-authors\"></div></div>"
        "<div class=\"workcard\"><div class=\"work-cover\">"
        "<a href=\"/work/503\"></a></div></div>";

    std::vector<Work> mw;
    AuthorToday::parseLibraryHtml(mobile, mw);
    check(mw.size() == 3, "mobile: three works", std::to_string(mw.size()));
    if (mw.size() == 3) {
        check(mw[0].title == "Мобильная книга", "mobile: title from div", mw[0].title);
        check(mw[0].author == "Иван Автор, Пётр Писатель", "mobile: authors from div", mw[0].author);
        check(mw[1].title == "Только из alt", "mobile: title from img alt", mw[1].title);
        check(mw[1].author.empty(), "mobile: no authors", mw[1].author);
        check(mw[2].title == "Работа 503", "mobile: fallback title", mw[2].title);
    }

    // ---- paging math -------------------------------------------------------
    check(ui::rowsPerPage(1200, 150) == 8, "rowsPerPage 1200/150",
          std::to_string(ui::rowsPerPage(1200, 150)));
    check(ui::rowsPerPage(100, 150) == 1, "rowsPerPage never below 1");
    check(ui::rowsPerPage(500, 0) == 1, "rowsPerPage guards zero row height");
    check(ui::pageCount(0, 8) == 1, "pageCount empty list");
    check(ui::pageCount(8, 8) == 1, "pageCount exact fit");
    check(ui::pageCount(9, 8) == 2, "pageCount one extra item");
    check(ui::pageCount(100, 8) == 13, "pageCount 100/8", std::to_string(ui::pageCount(100, 8)));
    check(ui::clampPage(-3, 5) == 0, "clampPage negative");
    check(ui::clampPage(9, 5) == 4, "clampPage overflow");
    check(ui::clampPage(2, 5) == 2, "clampPage inside");
    check(ui::firstIndex(2, 8) == 16, "firstIndex");

    // ---- file naming -------------------------------------------------------
    check(AuthorToday::booksFileName("123", "Без страха и упрёка - 8", "fb2", "") ==
              "at-b123-bez-straha-i-upreka-8.fb2",
          "file name from title", AuthorToday::booksFileName("123", "Без страха и упрёка - 8", "fb2", ""));
    check(AuthorToday::booksFileName("1", "", "epub", "") == "at-b1.epub", "file name without title");
    check(AuthorToday::booksFileName("7", "Имя", "fb2", "book.epub") == "at-b7-imya.epub",
          "server file name wins", AuthorToday::booksFileName("7", "Имя", "fb2", "book.epub"));
    check(endsWith(AuthorToday::booksFileName("9", "Книга", "fb2", "x.FB2.ZIP"), ".fb2.zip"),
          "fb2.zip detected", AuthorToday::booksFileName("9", "Книга", "fb2", "x.FB2.ZIP"));

    // ---- storing downloads -------------------------------------------------
    std::string home = std::string(getenv("HOME") ? getenv("HOME") : "/tmp") + "/at-offline";
    std::string cleanup = "rm -rf \"" + home + "\"";
    int rc = system(cleanup.c_str());
    (void)rc;

    Config cfg;
    cfg.init(home);
    cfg.load();
    AuthorToday ata;
    ata.setup(cfg);

    std::string temp = cfg.home + "/download.tmp";
    std::string saved, err;

    util::writeFile(temp, kFb2);
    bool stored = ata.storeDownload(temp, "12345", "Без страха и упрёка - 8", "fb2", "", saved, err);
    check(stored, "fb2 stored", err);
    check(endsWith(saved, "at-b12345-bez-straha-i-upreka-8.fb2"), "fb2 path", saved);
    check(util::fileExists(saved), "fb2 file exists");
    std::string back;
    util::readFile(saved, back);
    check(back == kFb2, "fb2 bytes preserved", std::to_string((int)back.size()) + " bytes");
    check(!util::fileExists(temp), "temp file moved away");

    std::string marks;
    util::readFile(cfg.downloadedPath(), marks);
    check(marks.find("12345\t") != std::string::npos, "download recorded in downloaded.tsv");

    // HTML instead of a book: must be rejected and must not leave a "book".
    util::writeFile(temp, "<!DOCTYPE html><html><body>Войдите</body></html>");
    saved.clear();
    err.clear();
    stored = ata.storeDownload(temp, "777", "Ошибка", "fb2", "", saved, err);
    check(!stored, "html rejected");
    check(err.find("вход") != std::string::npos || err.find("Страница") != std::string::npos ||
              err.find("страниц") != std::string::npos,
          "html rejection message", err);
    check(saved.empty(), "no saved path after rejection");
    check(!util::fileExists(cfg.books + "/at-b777-oshibka.fb2"), "no bogus book file");

    // Empty answer (site hiccup).
    util::writeFile(temp, "");
    err.clear();
    stored = ata.storeDownload(temp, "778", "", "fb2", "", saved, err);
    check(!stored, "empty answer rejected");
    check(err.find("пустой") != std::string::npos, "empty answer message", err);

    // ---- download marks survive a restart (cached list, no network) ----------
    util::writeFile(cfg.libraryCachePath(), "555\tКнига первая\tАвтор\n556\tКнига вторая\tАвтор\n");
    util::writeFile(cfg.books + "/at-b555.fb2", "<FictionBook/>");
    util::writeFile(cfg.downloadedPath(),
                    "555\t" + cfg.books + "/at-b555.fb2\n" +
                        "556\t" + cfg.books + "/at-b556-missing.fb2\n");

    std::vector<Work> cached;
    ata.loadCachedLibrary(cached);
    check(cached.size() == 2, "cached library loaded", std::to_string(cached.size()));
    ata.applyDownloadMarks(cached);
    check(!cached.empty() && cached[0].downloaded(), "cached work marked as downloaded");
    check(cached.size() == 2 && !cached[1].downloaded(),
          "mark ignored when the file is gone", cached.size() == 2 ? cached[1].localPath : "");

    printf("\n%s (%d failure(s))\n", failures == 0 ? "ALL OFFLINE TESTS PASSED" : "OFFLINE TESTS FAILED",
           failures);
    return failures == 0 ? 0 : 1;
}
