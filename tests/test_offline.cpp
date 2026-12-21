// Offline tests: paging math and the "download landed on the device" logic.
// No network, no InkView. Build & run: bash scripts/test_offline.sh
#include <cstdio>
#include <cstdlib>
#include <string>

#include <openssl/evp.h>
#include <openssl/pem.h>

#include "../app/src/ata.h"
#include "../app/src/config.h"
#include "../app/src/fb2.h"
#include "../app/src/update.h"
#include "../app/src/reader.h"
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

    // ---- what the site serves today (checked against the live pages) --------
    // Mobile "Моя библиотека": not a single /work/ link - the id sits on the card,
    // the title/author are plain divs. This is the case that used to parse to zero
    // works, so the app reported "Нужно войти в аккаунт author.today".
    const std::string mobileShelf =
        "<div class=\"works shelf fixed-size-workcards\">"
        "<div class=\"workcard no-status\" data-work-id=\"615782\" "
        "data-work='{\"id\":615782,\"state\":\"reading\",\"isLiked\":false,\"marks\":[],"
        "\"format\":\"EBook\"}'>"
        "<div class=\"work-cover-wrapper\"><div class=\"work-cover\"><div class=\"work-cover-content\">"
        "<img src=\"https://cm.author.today/content/cover.jpg?width=153&amp;height=200\" alt=\"\" "
        "class=\"cover-image ebook-cover-image\" /></div></div></div>"
        "<div class=\"workcard-title\">Хроники Тириса. Книга 5</div>"
        "<div class=\"workcard-authors\">Василий Маханенко</div></div>"
        "<div class=\"workcard no-status\" data-work-id=\"632893\" "
        "data-work='{\"id\":632893,\"state\":\"reading\",\"isLiked\":false,\"marks\":[],"
        "\"format\":\"EBook\"}'>"
        "<div class=\"work-cover-wrapper\"><div class=\"work-cover\"><div class=\"work-cover-content\">"
        "<img src=\"cover2.jpg\" alt=\"\" class=\"cover-image ebook-cover-image\" /></div></div></div>"
        "<div class=\"workcard-title\">Повод к вызову. Конец света по талону</div>"
        "<div class=\"workcard-authors\">Ольга Риви, Вадим Фарг</div></div>"
        "</div>";

    std::vector<Work> shelf;
    AuthorToday::parseLibraryHtml(mobileShelf, shelf);
    check(shelf.size() == 2, "shelf: works without /work/ links", std::to_string(shelf.size()));
    if (shelf.size() == 2) {
        check(shelf[0].id == "615782", "shelf: id from data-work-id", shelf[0].id);
        check(shelf[0].title == "Хроники Тириса. Книга 5", "shelf: clean title", shelf[0].title);
        check(shelf[0].author == "Василий Маханенко", "shelf: author", shelf[0].author);
        check(shelf[1].author == "Ольга Риви, Вадим Фарг", "shelf: two authors", shelf[1].author);
    }

    // Desktop "Библиотека": id="work-N" on the card, title in <h4>, authors in <h5>.
    // The old parser glued the authors into the title ("… Книга 5 Василий Маханенко").
    const std::string desktopShelf =
        "<div class=\"bookcard\" id=\"work-615782\" "
        "data-work='{\"id\":615782,\"state\":\"reading\",\"isLiked\":false,\"marks\":[]}'>"
        "<div class=\"bookcard-content\"><div class=\"book-cover cover-with-buttons\">"
        "<div class=\"book-cover-content \"><div class=\"cover-image fade-box ebook-cover-image\">"
        "<img data-src=\"https://cm.author.today/content/cover.jpg\" alt=\"Обложка\" "
        "src=\"data:image/gif;base64,R0lGOD\" class=\"lazyload\"></div>"
        "<a data-pjax href=\"/work/615782\" class=\"book-cover-content-overlay\"></a></div>"
        "</div></div><div class=\"bookcard-footer\">"
        "<h4 class=\"bookcard-title\"><a href=\"/work/615782\">Хроники Тириса. Книга 5</a></h4>"
        "<h5 class=\"bookcard-authors\"><a data-pjax=\"\" href=\"/u/mahanenkovm/works\">"
        "Василий Маханенко</a></h5></div></div>";

    std::vector<Work> deskshelf;
    AuthorToday::parseLibraryHtml(desktopShelf, deskshelf);
    check(deskshelf.size() == 1, "desktop shelf: one card", std::to_string(deskshelf.size()));
    if (!deskshelf.empty()) {
        check(deskshelf[0].title == "Хроники Тириса. Книга 5", "desktop shelf: title without author",
              deskshelf[0].title);
        check(deskshelf[0].author == "Василий Маханенко", "desktop shelf: author",
              deskshelf[0].author);
    }

    // ---- session detection -------------------------------------------------
    // Anonymous /home/library is a public "собери свою библиотеку" page: no cards,
    // no logout, stays on /home/library. It must NOT look like a session.
    HttpResult anonymous;
    anonymous.status = 200;
    anonymous.url = "https://author.today/home/library";
    anonymous.body =
        "<html><head><title>Собери свою личную библиотеку</title></head><body>"
        "<div class=\"login-screen\"><button>Войти</button></div></body></html>";
    check(!AuthorToday::pageLooksLoggedIn(anonymous), "anonymous page: not logged in");

    // Logged-in mobile library: /home/library redirected to /u/<id>/library, the
    // logout is a JS call, the cards live on data-work-id.
    HttpResult personal;
    personal.status = 200;
    personal.url = "https://author.today/u/id30681446/library";
    personal.body = "<html><head><title>Моя библиотека / Владимир Кочетков</title></head><body>" +
                    mobileShelf +
                    "<a href=\"#\" onclick=\"app.logOff();\">Выйти</a></body></html>";
    check(AuthorToday::pageLooksLoggedIn(personal), "personal library: logged in");
    check(AuthorToday::extractUserName(personal.body) == "Владимир Кочетков",
          "mobile title gives the user name", AuthorToday::extractUserName(personal.body));

    // Logged-in but empty library: only the final URL tells the truth.
    HttpResult emptyLibrary;
    emptyLibrary.status = 200;
    emptyLibrary.url = "https://author.today/u/id30681446/library";
    emptyLibrary.body = "<html><head><title>Моя библиотека / Владимир Кочетков</title></head></html>";
    check(AuthorToday::pageLooksLoggedIn(emptyLibrary), "empty personal library: logged in");

    // Desktop menu keeps the plain logout link.
    HttpResult desktopSession;
    desktopSession.status = 200;
    desktopSession.url = "https://author.today/u/id30681446/library";
    desktopSession.body = "<html><body><a href=\"/account/logout\">Выход</a></body></html>";
    check(AuthorToday::pageLooksLoggedIn(desktopSession), "desktop logout link: logged in");
    check(AuthorToday::extractUserName("<title>Владимир Кочетков @id30681446 - Библиотека</title>") ==
              "Владимир Кочетков",
          "desktop title gives the user name");

    // ---- online reader: page parsing, decoding, text, wrapping --------------
    // The site embeds the chapter list into the page (and the key half for the
    // chapter text), the text itself is XOR-protected per UTF-16 unit.
    const std::string readerPage =
        "<html><body><script>app.setOptions({ isAuthenticated: true, userId: 192725, "
        "rootUrl: \"/\" });</script>"
        "<script>var o = { workId: 615782, workTitle: \"\\u0422\\u0435\\u0441\\u0442\", "
        "workForm: \"Novel\", authorName: '\u0418\u0432\u0430\u043d \u0410\u0432\u0442\u043e\u0440', "
        "protection: true, chapterId: 3002, chapters: ["
        "{\"textLength\":27107,\"id\":3001,\"title\":\"\\u0413\\u043b\\u0430\\u0432\\u0430 1\","
        "\"publishTime\":null},"
        "{\"textLength\":25983,\"id\":3002,\"title\":\"\\u0413\\u043b\\u0430\u0432\\u0430 2\","
        "\"publishTime\":null}], chapterProgress: 67.142857142857139, "
        "sessionId: \"5615f858-9c52-4eb7-ad66-02cc7dce6860\" };</script></body></html>";

    ReaderBook rbook;
    check(reader::parseBookPage(readerPage, rbook), "reader page: chapter list found");
    check(rbook.title == "Тест", "reader page: escaped title", rbook.title);
    check(rbook.author == "Иван Автор", "reader page: author in single quotes", rbook.author);
    check(rbook.userId == "192725", "reader page: user id", rbook.userId);
    check(rbook.chapters.size() == 2, "reader page: two chapters",
          std::to_string(rbook.chapters.size()));
    if (rbook.chapters.size() == 2) {
        check(rbook.chapters[0].id == "3001", "reader page: first chapter id");
        check(rbook.chapters[0].title == "Глава 1", "reader page: decoded chapter title",
              rbook.chapters[0].title);
        check(rbook.chapters[0].textLength == 27107, "reader page: text length",
              std::to_string(rbook.chapters[0].textLength));
    }
    check(rbook.startIndex() == 1, "reader page: start chapter from site",
          std::to_string(rbook.startIndex()));
    // The site remembers the exact place inside the chapter, not just the chapter.
    check(rbook.startProgress > 67.0 && rbook.startProgress < 67.2,
          "reader page: chapter progress from site", std::to_string(rbook.startProgress));
    check(rbook.sessionId == "5615f858-9c52-4eb7-ad66-02cc7dce6860",
          "reader page: session id for progress reporting", rbook.sessionId);

    // Chapter decoding: the JS does charCodeAt(i) ^ key[i % key.length] with
    // key = reverse(Reader-Secret) + "@_@" + userId. Encode a known text the same
    // way (per UTF-16 unit), then let the app decode it.
    const std::string secret = "c2VjcmV0LWZvci10aGUtdGVzdC0xMjM0NTY3OA==";
    const std::string uid = "192725";
    const std::string plain = "<p>Привет, мир! Ёлка и тире \u2014 проверка.</p>";
    const std::vector<unsigned> plainUnits = util::jsonStringUnits("\"" + plain + "\"", 0);
    std::string key = std::string(secret.rbegin(), secret.rend()) + "@_@" + uid;
    std::string cipherJson = "{\"isSuccessful\":true,\"data\":{\"text\":\"";
    for (size_t i = 0; i < plainUnits.size(); i++) {
        unsigned mixed = plainUnits[i] ^ (unsigned char)key[i % key.size()];
        char buf[8];
        snprintf(buf, sizeof(buf), "\\u%04x", mixed);
        cipherJson += buf;
    }
    cipherJson += "\"}}";
    std::string decoded = reader::decodeChapter(cipherJson, secret, uid);
    check(decoded == plain, "chapter: xor decode round-trip", decoded.substr(0, 40));

    // HTML -> text: block tags separate paragraphs, <br> and entities are handled,
    // scripts never leak into the text.
    std::string text = reader::htmlToText(
        "<p>Первый абзац.</p><p>Второй<br>с переносом &amp; сущностью.</p>"
        "<script>alert(1)</script><div>Третий</div>");
    check(text == "Первый абзац.\n\nВторой с переносом & сущностью.\n\nТретий",
          "chapter: html to text", text);

    // Word wrap with a trivial measure (10 px per byte, ASCII words only). Paragraphs
    // are not separated by blank lines: the first line carries a first-line indent.
    reader::MeasureFn measure = [](const std::string &s) { return (int)s.size() * 10; };
    std::vector<reader::TextLine> wrapped = reader::wrapText("aaa bbb ccc ddd ee", 70, 0, measure);
    check(wrapped.size() == 3, "wrap: line count", std::to_string(wrapped.size()));
    if (wrapped.size() == 3) {
        check(wrapped[0].text == "aaa bbb", "wrap: first line", wrapped[0].text);
        check(wrapped[0].paragraphStart, "wrap: first line starts a paragraph");
        check(!wrapped[1].paragraphStart, "wrap: continuation line has no indent");
        check(wrapped[2].text == "ee", "wrap: last line", wrapped[2].text);
    }

    // First-line indent: the first line of a paragraph gets less width (100 - 30).
    std::vector<reader::TextLine> indented = reader::wrapText("aaa bbb ccc\nccc", 100, 30, measure);
    check(indented.size() == 3, "indent: line count", std::to_string(indented.size()));
    if (indented.size() == 3) {
        check(indented[0].text == "aaa bbb" && indented[0].paragraphStart,
              "indent: paragraph line fits in reduced width", indented[0].text);
        check(indented[1].text == "ccc" && !indented[1].paragraphStart, "indent: next line full width");
        check(indented[2].text == "ccc" && indented[2].paragraphStart,
              "indent: second paragraph starts with an indent");
    }

    // Blank lines between paragraphs are dropped: the indent shows a new paragraph.
    std::vector<reader::TextLine> noBlank = reader::wrapText("aaa\n\nbbb", 100, 0, measure);
    check(noBlank.size() == 2, "wrap: no empty line between paragraphs",
          std::to_string(noBlank.size()));
    if (noBlank.size() == 2) check(noBlank[1].paragraphStart, "wrap: next paragraph flagged");

    std::vector<reader::TextLine> longWord = reader::wrapText("aaaaaaaaaaaaaaaa", 50, 0, measure);
    check(longWord.size() >= 4, "wrap: long word is broken",
          std::to_string(longWord.size()));

    std::vector<reader::TextLine> many(25);
    for (size_t i = 0; i < many.size(); i++) many[i].text = "line";
    std::vector<size_t> pages = reader::paginate(many, 10);
    check(pages.size() == 3 && pages[0] == 0 && pages[1] == 10 && pages[2] == 20,
          "paginate: page starts", std::to_string(pages.size()));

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

    // ---- chapter cache: opening a cached chapter must not need the network ----
    ReaderBook book;
    book.workId = "2002";
    book.userId = "4242";
    check(!ata.hasCachedChapter(book, "3001"), "chapter not cached yet");
    util::writeFile(cfg.chapterPath(book.workId, "3001"), "Текст главы");
    check(ata.hasCachedChapter(book, "3001"), "chapter cache detected");
    check(!ata.hasCachedChapter(book, "3002"), "other chapter still not cached");
    util::writeFile(cfg.chapterPath(book.workId, "3003"), "");
    check(!ata.hasCachedChapter(book, "3003"), "empty cache file is not a cache hit");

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

    // ---- library state parsing (work/updateLibrary round-trip) --------------
    const std::string stateHtml =
        "<div class=\"workcard\" data-work-id=\"777\" "
        "data-work='{\"id\":777,\"state\":\"reading\",\"isLiked\":false,\"marks\":[]}'></div>"
        "<div class=\"workcard\" data-work-id=\"778\" "
        "data-work='{\"id\":778,\"state\":\"finished\",\"isLiked\":false,\"marks\":[]}'></div>";
    std::string state;
    check(AuthorToday::parseLibraryState(stateHtml, "777", state) && state == "reading",
          "library state parsed", state);
    state.clear();
    check(AuthorToday::parseLibraryState(stateHtml, "778", state) && state == "finished",
          "other work state parsed", state);
    check(!AuthorToday::parseLibraryState(stateHtml, "999", state), "unknown work has no state");

    std::vector<Work> stateWorks;
    AuthorToday::parseLibraryHtml(stateHtml, stateWorks);
    check(stateWorks.size() == 2, "state fixture parsed", std::to_string(stateWorks.size()));
    if (stateWorks.size() == 2) {
        check(stateWorks[0].state == "reading", "work keeps its shelf (reading)",
              stateWorks[0].state);
        check(stateWorks[1].state == "finished", "work keeps its shelf (finished)",
              stateWorks[1].state);
    }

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

    // ---- local FB2 books (the built-in reader) ------------------------------
    {
        const char *plain = getenv("AT_FB2_PLAIN");
        const char *zipped = getenv("AT_FB2_ZIP");
        std::string xml;
        std::string fb2Err;
        ReaderBook book;
        std::vector<std::string> texts;
        bool readPlain = plain && fb2::readBookFile(plain, xml, fb2Err);
        check(readPlain, "fb2 file read", fb2Err);
        bool parsed = readPlain && fb2::parseFb2(xml, book, texts, fb2Err);
        check(parsed, "fb2 parsed", fb2Err);
        check(book.title == "Тестовая книга", "fb2 book title", book.title);
        check(book.author == "Иван Петров", "fb2 author", book.author);
        check(book.chapters.size() == 2, "fb2 chapters",
              std::to_string(book.chapters.size()));
        if (book.chapters.size() == 2) {
            check(book.chapters[0].title == "Глава первая", "fb2 chapter title",
                  book.chapters[0].title);
            check(texts[0].find("Первый абзац") != std::string::npos, "fb2 first paragraph");
            check(texts[0].find("Второй абзац") != std::string::npos, "fb2 second paragraph");
            check(texts[0].find("Глава первая") == std::string::npos,
                  "fb2 heading is not repeated in the body");
            check(texts[1].find("второй главы") != std::string::npos, "fb2 chapter text");
        }

        std::string zippedXml;
        std::string zipErr;
        bool readZip = zipped && fb2::readBookFile(zipped, zippedXml, zipErr);
        check(readZip, "fb2 read from zip", zipErr);
        ReaderBook zipBook;
        std::vector<std::string> zipTexts;
        check(readZip && fb2::parseFb2(zippedXml, zipBook, zipTexts, zipErr),
              "fb2 parsed from zip", zipErr);
        check(zipBook.chapters.size() == 2, "zip chapters",
              std::to_string(zipBook.chapters.size()));
    }

    // ---- mapping local FB2 chapters onto the site's chapter list -------------
    {
        std::vector<ReaderChapter> local;
        ReaderChapter l1;
        l1.id = "0";
        l1.title = "Глава 1. Начало";
        local.push_back(l1);
        ReaderChapter l2;
        l2.id = "1";
        l2.title = "Глава 2. Продолжение";
        local.push_back(l2);
        ReaderChapter l3;
        l3.id = "2";
        l3.title = "Эпилог";
        local.push_back(l3);

        std::vector<ReaderChapter> site;
        ReaderChapter s1;
        s1.id = "9001";
        s1.title = "Глава 1. Начало";
        s1.textLength = 1000;
        site.push_back(s1);
        ReaderChapter s2;
        s2.id = "9002";
        s2.title = "Глава 2. Продолжение";
        s2.textLength = 2000;
        site.push_back(s2);

        check(reader::mapChapter(local, 0, site) == 0, "local chapter mapped by title (first)");
        check(reader::mapChapter(local, 1, site) == 1, "local chapter mapped by title (second)");
        check(reader::mapChapter(local, 2, site) == 1, "unknown chapter falls back proportionally");
        check(reader::mapChapter(local, 0, std::vector<ReaderChapter>()) == 0,
              "empty site list maps to the first chapter");
    }


    // ---- OTA update helpers ---------------------------------------------------
    {
        const std::string manifest =
            "{\"version\":\"1.3\",\"url\":\"author.today.app\","
            "\"sig\":\"author.today.app.sig\",\"sha256\":\"AABBCC\","
            "\"size\":1234567,\"notes\":\"Строка 1\\nСтрока 2 \\\"в кавычках\\\"\"}";
        UpdateInfo info;
        std::string updateErr;
        bool parsed = update::parseManifest(manifest, info, updateErr);
        check(parsed, "manifest parsed", updateErr);
        check(info.version == "1.3", "manifest version", info.version);
        check(info.url == "author.today.app", "manifest url", info.url);
        check(info.sigUrl == "author.today.app.sig", "manifest sig url", info.sigUrl);
        check(info.sha256 == "aabbcc", "manifest sha lowercase", info.sha256);
        check(info.size == 1234567, "manifest size", std::to_string(info.size));
        check(info.notes.find("Строка 1\nСтрока 2 \"в кавычках\"") != std::string::npos,
              "manifest notes unescaped", info.notes);
        UpdateInfo broken;
        check(!update::parseManifest("{\"url\":\"x\"}", broken, updateErr),
              "manifest without version rejected");

        check(update::versionNewer("1.2", "1.1"), "1.2 is newer than 1.1");
        check(!update::versionNewer("1.1", "1.2"), "1.1 is not newer than 1.2");
        check(!update::versionNewer("1.2", "1.2"), "same version is not newer");
        check(update::versionNewer("1.10", "1.9"), "1.10 is newer than 1.9");
        check(update::versionNewer("2.0", "1.99"), "2.0 is newer than 1.99");
        check(update::versionNewer("1.2.1", "1.2"), "1.2.1 is newer than 1.2");

        const std::string base =
            "https://github.com/flasheks/author-today-pocketbook/"
            "releases/latest/download/latest.json";
        check(update::resolveUrl(base, "author.today.app") ==
                  "https://github.com/flasheks/author-today-pocketbook/releases/latest/download/"
                  "author.today.app",
              "relative url resolved next to the manifest");
        check(update::resolveUrl(base, "https://example.com/a.app") ==
                  "https://example.com/a.app",
              "absolute url kept");
        check(update::resolveUrl(base, "/raw/x") == "https://github.com/raw/x",
              "root-relative url resolved");

        check(update::sha256Hex("abc") ==
                  "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
              "sha256 of abc", update::sha256Hex("abc"));

        // Signature check with the test RSA key (fixtures signed with openssl dgst).
        const char *pubPath = getenv("AT_TEST_PUBKEY");
        const char *sigPath = getenv("AT_TEST_SIG");
        const char *payloadPath = getenv("AT_TEST_PAYLOAD");
        std::string publicPem;
        std::string signature;
        std::string payload;
        bool fixturesLoaded = pubPath && sigPath && payloadPath &&
                              util::readFile(pubPath, publicPem) &&
                              util::readFile(sigPath, signature) &&
                              util::readFile(payloadPath, payload);
        if (fixturesLoaded) {
            // readFile is binary-safe; strip a trailing newline if an editor added one
            while (!payload.empty() && payload[payload.size() - 1] == '\n') {
                payload.erase(payload.size() - 1);
            }
        }
        check(fixturesLoaded, "signature fixtures loaded");
        if (fixturesLoaded) {
            check(update::verifySignature(payload, signature, publicPem),
                  "valid signature accepted");
            check(!update::verifySignature(payload + "!", signature, publicPem),
                  "tampered payload rejected");
            check(!update::verifySignature(payload, signature, ""),
                  "missing key rejected");
            check(!update::verifySignature(payload, "garbage", publicPem),
                  "garbage signature rejected");
        }

        check(!update::looksLikeArmApp("not an executable"),
              "text is not an ARM app");
        const char *appPath = getenv("AT_TEST_APP");
        std::string appBytes;
        if (appPath && util::readFile(appPath, appBytes)) {
            check(update::looksLikeArmApp(appBytes), "built app looks like an ARM ELF");
        }
    }

    printf("\n%s (%d failure(s))\n", failures == 0 ? "ALL OFFLINE TESTS PASSED" : "OFFLINE TESTS FAILED",
           failures);
    return failures == 0 ? 0 : 1;
}
