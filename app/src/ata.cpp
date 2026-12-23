#include "ata.h"

#include <netdb.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "util.h"

namespace {

// ATA_BASE_URL lets the test harness point the app at a local fake site.
#ifndef ATA_BASE_URL
#define ATA_BASE_URL "https://author.today"
#endif
const char *kBase = ATA_BASE_URL;

// Extracts the value of an attribute inside the first <input ...> tag that also
// contains the given name attribute. Handles both attribute orders.
bool inputValue(const std::string &html, const std::string &inputName, std::string &value) {
    size_t pos = 0;
    while ((pos = html.find("<input", pos)) != std::string::npos) {
        size_t end = html.find('>', pos);
        if (end == std::string::npos) return false;
        std::string tag = html.substr(pos, end - pos);
        if (util::contains(tag, "name=\"" + inputName + "\"")) {
            size_t v = tag.find("value=\"");
            if (v == std::string::npos) return false;
            size_t vEnd = tag.find('"', v + 7);
            if (vEnd == std::string::npos) return false;
            value = util::htmlUnescape(tag.substr(v + 7, vEnd - v - 7));
            return true;
        }
        pos = end;
    }
    return false;
}

// Text inside the anchor that starts at `pos` (pos points at '<a').
std::string anchorText(const std::string &html, size_t pos, size_t limit = 400) {
    size_t open = html.find('>', pos);
    if (open == std::string::npos) return "";
    size_t close = html.find("</a>", open);
    if (close == std::string::npos) return "";
    size_t len = close - open - 1;
    if (len > limit) len = limit;
    return util::collapseSpaces(util::stripTags(html.substr(open + 1, len)));
}

// Finds `class="name"` or `class="name ..."` inside [from, to).
size_t findClass(const std::string &html, size_t from, size_t to, const std::string &name) {
    std::string needle = "class=\"" + name;
    size_t pos = from;
    while (pos < to) {
        pos = html.find(needle, pos);
        if (pos == std::string::npos || pos >= to) return std::string::npos;
        size_t after = pos + needle.size();
        if (after < html.size() && (html[after] == '"' || html[after] == ' ')) return pos;
        pos = after;
    }
    return std::string::npos;
}

// Text of the element whose class starts with `name` inside [from, to):
//   <div class="workcard-title">Название</div>          (mobile cards)
//   <h4 class="bookcard-title"><a href="/work/1">…</a></h4>   (desktop cards)
// The closing tag is matched by its own name, so h4/h5 work as well as div.
std::string textByClass(const std::string &html, size_t from, size_t to, const std::string &name) {
    size_t cls = findClass(html, from, to, name);
    if (cls == std::string::npos) return "";

    size_t tagStart = html.rfind('<', cls);
    if (tagStart == std::string::npos) return "";
    size_t tagEnd = html.find('>', tagStart);
    if (tagEnd == std::string::npos || tagEnd >= to) return "";

    std::string tag;
    for (size_t i = tagStart + 1; i < tagEnd; i++) {
        char c = html[i];
        if (c >= 'A' && c <= 'Z') tag += (char)(c - 'A' + 'a');
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) tag += c;
        else break;
    }
    if (tag.empty() || tag == "input" || tag == "img" || tag == "br" || tag == "meta") return "";

    const std::string open = "<" + tag;
    const std::string close = "</" + tag + ">";
    int depth = 1;
    size_t pos = tagEnd + 1;
    while (pos < to) {
        size_t closePos = html.find(close, pos);
        if (closePos == std::string::npos || closePos >= to) return "";
        size_t openPos = html.find(open, pos);
        if (openPos != std::string::npos && openPos < closePos) {
            size_t after = openPos + open.size();
            char next = after < html.size() ? html[after] : '>';
            if (next == ' ' || next == '>' || next == '/' || next == '\t' || next == '\n' ||
                next == '\r') {
                depth++;
            }
            pos = after;
            continue;
        }
        depth--;
        if (depth == 0) {
            return util::collapseSpaces(
                util::stripTags(html.substr(tagEnd + 1, closePos - tagEnd - 1)));
        }
        pos = closePos + close.size();
    }
    return "";
}

// <img alt="Обложка <title>"> - last-resort title source.
std::string altTitle(const std::string &html, size_t from, size_t to) {
    static const std::string prefix = "alt=\"Обложка ";
    size_t pos = html.find(prefix, from);
    if (pos == std::string::npos || pos >= to) return "";
    size_t start = pos + prefix.size();
    size_t end = html.find('"', start);
    if (end == std::string::npos || end > to) return "";
    return util::collapseSpaces(util::htmlUnescape(html.substr(start, end - start)));
}

std::string firstVisibleError(const std::string &html) {
    size_t start = 0;
    while ((start = util::findCI(html, "error-messages", start)) != std::string::npos) {
        size_t tagStart = html.rfind('<', start);
        size_t close = html.find("</ul>", start);
        if (tagStart == std::string::npos || close == std::string::npos) break;
        std::string text = util::collapseSpaces(util::stripTags(html.substr(start, close - start)));
        if (!text.empty()) return text;
        start = close;
    }
    return "";
}

// Reads a JSON string starting at the first quote at/after `from`.
std::string jsonStringAt(const std::string &json, size_t from) {
    size_t q = json.find('"', from);
    if (q == std::string::npos) return "";
    std::string out;
    for (size_t i = q + 1; i < json.size(); i++) {
        char c = json[i];
        if (c == '\\' && i + 1 < json.size()) {
            char n = json[++i];
            if (n == 'n') out += '\n';
            else if (n == 't') out += '\t';
            else if (n == 'r') out += '\r';
            else if (n == 'u' && i + 4 < json.size()) {
                unsigned cp = 0;
                bool ok = true;
                for (int k = 1; k <= 4; k++) {
                    char h = json[i + k];
                    int v;
                    if (h >= '0' && h <= '9') v = h - '0';
                    else if (h >= 'a' && h <= 'f') v = h - 'a' + 10;
                    else if (h >= 'A' && h <= 'F') v = h - 'A' + 10;
                    else { ok = false; break; }
                    cp = cp * 16 + (unsigned)v;
                }
                if (ok) {
                    i += 4;
                    if (cp < 0x80) {
                        out += (char)cp;
                    } else if (cp < 0x800) {
                        out += (char)(0xC0 | (cp >> 6));
                        out += (char)(0x80 | (cp & 0x3F));
                    } else {
                        out += (char)(0xE0 | (cp >> 12));
                        out += (char)(0x80 | ((cp >> 6) & 0x3F));
                        out += (char)(0x80 | (cp & 0x3F));
                    }
                }
            } else {
                out += n;
            }
            continue;
        }
        if (c == '"') return out;
        out += c;
    }
    return out;
}

bool jsonBoolField(const std::string &json, const std::string &field, bool &value) {
    size_t p = json.find("\"" + field + "\"");
    if (p == std::string::npos) return false;
    size_t colon = json.find(':', p);
    if (colon == std::string::npos) return false;
    size_t i = colon + 1;
    while (i < json.size() && (unsigned char)json[i] <= ' ') i++;
    if (json.compare(i, 4, "true") == 0) {
        value = true;
        return true;
    }
    if (json.compare(i, 5, "false") == 0) {
        value = false;
        return true;
    }
    return false;
}

std::string jsonFirstMessage(const std::string &json) {
    size_t p = json.find("\"messages\"");
    if (p == std::string::npos) return "";
    size_t bracket = json.find('[', p);
    if (bracket == std::string::npos) return "";
    size_t q = json.find('"', bracket);
    if (q == std::string::npos) return "";
    return jsonStringAt(json, q);
}

// The reader says "isSuccessful": false with a machine-readable code in messages:
// Unauthorized / Paid / Suspended / Unadulted (see the site's reader JS).
std::string readerAccessMessage(const std::string &code) {
    if (code == "Unauthorized") return "Сайт требует вход: откройте «Вход» и авторизуйтесь";
    if (code == "Paid") return "Книга платная и не открыта этому аккаунту — сайт не даёт текст";
    if (code == "Suspended") return "Доступ к главам приостановлен сайтом";
    if (code == "Unadulted") return "Сайт требует подтвердить возраст (18+) в профиле";
    if (code.empty()) return "Сайт не отдал текст главы";
    return code;
}

bool looksLikeHtml(const std::string &path) {
    std::string head;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return true;
    char buf[512];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    if (n == 0) return true;
    buf[n] = 0;
    head.assign(buf, n);
    std::string lower = util::toLowerAscii(head);
    return util::contains(lower, "<!doctype html") || util::contains(lower, "<html") ||
           util::contains(lower, "{\"") ;
}

} // namespace

const char *AuthorToday::baseUrl() { return kBase; }

void AuthorToday::setup(const Config &cfg) {
    cfg_ = cfg;
    http_.configure(cfg_.cookiesPath(), "");
}

bool AuthorToday::hasCookies() const {
    return authenticated_ || util::fileExists(cfg_.cookiesPath());
}

// A session cookie is a password: keep it in the file as soon as we have one, so a
// device that dies or kills the app does not ask for the password again.
void AuthorToday::markAuthenticated(bool value) {
    authenticated_ = value;
    if (value) http_.flushCookies();
}

void AuthorToday::log(const std::string &line) const {
    FILE *f = fopen(cfg_.debugLogPath().c_str(), "a");
    if (!f) return;
    time_t now = time(nullptr);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tmv);
    fprintf(f, "[%s] %s\n", stamp, line.c_str());
    fclose(f);
}

bool AuthorToday::checkSession(std::string &userName) {
    HttpResult page = http_.get(std::string(kBase) + "/home/library");
    if (!page.ok()) {
        lastError_ = page.error.empty() ? ("HTTP " + std::to_string(page.status)) : page.error;
        log("session check failed: " + lastError_);
        return false;
    }
    bool loggedIn = pageLooksLoggedIn(page);
    markAuthenticated(loggedIn);
    if (loggedIn) userName = extractUserName(page.body);
    log(std::string("session: ") + (loggedIn ? "logged in" : "anonymous") +
        (page.url.empty() ? "" : " (" + page.url + ")"));
    return loggedIn;
}

bool AuthorToday::login(const std::string &user, const std::string &password,
                        const std::string &code, std::string &err) {
    HttpResult loginPage = http_.get(std::string(kBase) + "/account/login");
    if (!loginPage.ok()) {
        err = "Не удалось открыть страницу входа: " +
              (loginPage.error.empty() ? "HTTP " + std::to_string(loginPage.status) : loginPage.error);
        log("login page: " + err);
        return false;
    }
    std::string token;
    if (!inputValue(loginPage.body, "__RequestVerificationToken", token)) {
        err = "Не найден antiforgery-токен на странице входа";
        return false;
    }

    std::string form = "__RequestVerificationToken=" + util::urlEncode(token);
    form += "&Login=" + util::urlEncode(user);
    form += "&Password=" + util::urlEncode(password);
    form += "&RememberMe=True";
    if (!code.empty()) form += "&Code=" + util::urlEncode(code);

    HttpResult post = http_.post(std::string(kBase) + "/account/login", form);
    if (!post.ok()) {
        err = "Ошибка запроса входа: " +
              (post.error.empty() ? "HTTP " + std::to_string(post.status) : post.error);
        log("login post: " + err);
        return false;
    }

    // The login endpoint answers with JSON:
    //   {"isSuccessful":false,"isWarning":false,"messages":["Неверный логин или пароль."],"data":null}
    // and, for an unknown device, isSuccessful:true with data.confirmEmailEnabled /
    // data.twoFactorEnabled — the session only starts after the code from the e-mail.
    bool verdict = false;
    if (jsonBoolField(post.body, "isSuccessful", verdict)) {
        if (verdict) {
            bool needEmailCode = false;
            bool needTwoFactor = false;
            jsonBoolField(post.body, "confirmEmailEnabled", needEmailCode);
            jsonBoolField(post.body, "twoFactorEnabled", needTwoFactor);
            if (needEmailCode || needTwoFactor) {
                if (code.empty()) {
                    err = needTwoFactor
                              ? "Сайт требует код двухфакторной аутентификации — введите его в поле «Код» и войдите снова"
                              : "Сайт подтверждает вход с нового устройства: введите код из письма в поле «Код» и войдите снова";
                    log("login needs a confirmation code");
                    return false;
                }
                err = "Код не подошёл — проверьте его и попробуйте снова";
                log("login: code not accepted");
                return false;
            }
            markAuthenticated(true);
            log("login ok (json) for " + user);
            return true;
        }
        std::string message = jsonFirstMessage(post.body);
        err = message.empty() ? "Неверный логин или пароль." : message;
        log("login rejected: " + err);
        return false;
    }

    // Fallback for the older HTML flow, in case the endpoint changes back.
    std::string name;
    if (checkSession(name)) {
        log("login ok (html) for " + user);
        return true;
    }

    std::string visible = firstVisibleError(post.body);
    if (visible.empty()) visible = firstVisibleError(loginPage.body);
    if (visible.empty()) {
        err = "Вход не выполнен. Возможно, сайт требует код подтверждения с почты — "
              "введите его в поле «Код» и попробуйте снова.";
    } else {
        err = visible;
    }
    log("login failed: " + err);
    return false;
}

void AuthorToday::logout() {
    authenticated_ = false;
    http_.clearCookies();
    log("logout");
}

void AuthorToday::parseLibraryHtml(const std::string &html, std::vector<Work> &works) {
    works.clear();

    // автор.точка сегодня отдаёт три вида карточек одного и того же:
    //   ссылка   <a href="/work/123">Название</a>                  (десктоп, главная)
    //   карточка <div class="workcard" data-work-id="123" …>       (мобильная библиотека)
    //   карточка <div class="bookcard" id="work-123" …>            (десктопная библиотека)
    // В мобильной вёрстке библиотеки ссылок на /work/ нет вообще, поэтому id
    // собирается из всех трёх мест, а порядок карточек берётся по позиции в HTML.
    struct Found {
        std::string id;
        size_t firstPos;
        std::string anchorTitle;
    };
    std::vector<Found> found;

    auto addId = [&found](const std::string &id, size_t pos, const std::string &title) {
        for (size_t i = 0; i < found.size(); i++) {
            if (found[i].id == id) {
                if (pos < found[i].firstPos) found[i].firstPos = pos;
                if (title.size() > found[i].anchorTitle.size()) found[i].anchorTitle = title;
                return;
            }
        }
        Found f;
        f.id = id;
        f.firstPos = pos;
        f.anchorTitle = title;
        found.push_back(f);
    };

    size_t pos = 0;
    while ((pos = html.find("href=\"/work/", pos)) != std::string::npos) {
        size_t idStart = pos + 12;  // strlen("href=\"/work/")
        size_t idEnd = idStart;
        while (idEnd < html.size() && html[idEnd] >= '0' && html[idEnd] <= '9') idEnd++;
        if (idEnd == idStart) {
            pos = idEnd;
            continue;
        }
        std::string id = html.substr(idStart, idEnd - idStart);
        size_t anchorStart = html.rfind('<', pos);
        std::string text =
            anchorStart == std::string::npos ? std::string() : anchorText(html, anchorStart, 300);
        addId(id, anchorStart == std::string::npos ? pos : anchorStart, text);
        pos = idEnd;
    }

    const char *idMarkers[] = {"data-work-id=\"", "id=\"work-"};
    for (size_t m = 0; m < sizeof(idMarkers) / sizeof(idMarkers[0]); m++) {
        std::string marker = idMarkers[m];
        size_t p = 0;
        while ((p = html.find(marker, p)) != std::string::npos) {
            size_t idStart = p + marker.size();
            size_t idEnd = idStart;
            while (idEnd < html.size() && html[idEnd] >= '0' && html[idEnd] <= '9') idEnd++;
            if (idEnd == idStart) {
                p = idStart;
                continue;
            }
            addId(html.substr(idStart, idEnd - idStart), p, "");
            p = idEnd;
        }
    }

    std::stable_sort(found.begin(), found.end(), [](const Found &a, const Found &b) {
        return a.firstPos < b.firstPos;
    });

    works.reserve(found.size());
    for (size_t i = 0; i < found.size(); i++) {
        // Cards are in document order, so the next work's first marker bounds this card.
        size_t windowStart = found[i].firstPos;
        size_t windowEnd = (i + 1 < found.size()) ? found[i + 1].firstPos : html.size();

        Work w;
        w.id = found[i].id;

        std::string title = textByClass(html, windowStart, windowEnd, "workcard-title");
        if (title.empty()) title = textByClass(html, windowStart, windowEnd, "bookcard-title");
        if (title.empty()) title = found[i].anchorTitle;
        if (title.empty()) title = altTitle(html, windowStart, windowEnd);
        w.title = title.empty() ? ("Работа " + w.id) : title;

        std::string authors = textByClass(html, windowStart, windowEnd, "workcard-authors");
        if (authors.empty()) authors = textByClass(html, windowStart, windowEnd, "bookcard-authors");
        if (authors.empty()) {
            // Desktop: one or more /u/<login>/works links after the cover/title anchor.
            size_t p = windowStart;
            int count = 0;
            while (p < windowEnd && count < 3) {
                size_t u = html.find("href=\"/u/", p);
                if (u == std::string::npos || u > windowEnd) break;
                size_t anchor = html.rfind('<', u);
                if (anchor != std::string::npos) {
                    std::string name = anchorText(html, anchor, 120);
                    if (!name.empty()) {
                        if (!authors.empty()) authors += ", ";
                        authors += name;
                        count++;
                    }
                }
                size_t close = html.find("</a>", u);
                p = close == std::string::npos ? u + 4 : close + 4;
            }
        }
        w.author = authors;

        // Shelf state lives next to the card: data-work='{"state":"reading",...}'.
        size_t statePos = html.find("\"state\":\"", windowStart);
        if (statePos != std::string::npos && statePos < windowEnd) {
            size_t valueStart = statePos + 9;  // strlen("\"state\":\"")
            size_t valueEnd = html.find('"', valueStart);
            if (valueEnd != std::string::npos && valueEnd < windowEnd) {
                w.state = html.substr(valueStart, valueEnd - valueStart);
            }
        }
        if (w.state.empty()) w.state = "reading";

        // Cover: <img src="https://cm.author.today/….jpg?…" class="cover-image …">
        size_t coverClass = html.find("cover-image", windowStart);
        if (coverClass != std::string::npos && coverClass < windowEnd) {
            size_t imgTag = html.rfind("<img", coverClass);
            if (imgTag != std::string::npos && imgTag >= windowStart) {
                size_t src = html.find("src=\"", imgTag);
                if (src != std::string::npos && src < coverClass) {
                    size_t valueStart = src + 5;
                    size_t valueEnd = html.find('"', valueStart);
                    if (valueEnd != std::string::npos && valueEnd < windowEnd) {
                        w.coverUrl = util::htmlUnescape(
                            html.substr(valueStart, valueEnd - valueStart));
                    }
                }
            }
        }
        works.push_back(w);
    }
}

// The library page shows books only for an authenticated session.
//   desktop: /account/logout link in the menu + .bookcard cards
//   mobile:  the menu logs out with JS (onclick="app.logOff();"), /home/library
//            redirects to /u/<id>/library, cards are .workcard + data-work-id
// Anonymous visitors get a public "собери свою библиотеку" page with no cards.
bool AuthorToday::pageLooksLoggedIn(const HttpResult &page) {
    const std::string &html = page.body;
    if (util::contains(html, "/account/logout")) return true;
    if (util::contains(html, "app.logOff()")) return true;
    std::vector<Work> works;
    parseLibraryHtml(html, works);
    if (!works.empty()) return true;
    if (util::contains(page.url, "/u/") && util::contains(page.url, "/library")) return true;
    return false;
}

// Both layouts put the account name into the page title:
//   mobile:  "Моя библиотека / Владимир Кочетков"
//   desktop: "Владимир Кочетков @id30681446 - Библиотека"
std::string AuthorToday::extractUserName(const std::string &html) {
    size_t open = util::findCI(html, "<title>");
    if (open == std::string::npos) return "";
    size_t close = html.find("</title>", open);
    if (close == std::string::npos) return "";
    std::string title =
        util::collapseSpaces(util::stripTags(html.substr(open + 7, close - open - 7)));

    size_t slash = title.rfind(" / ");
    if (slash != std::string::npos) return util::trim(title.substr(slash + 3));
    size_t at = title.find(" @id");
    if (at != std::string::npos) return util::trim(title.substr(0, at));
    return "";
}

std::string AuthorToday::downloadUrl(const std::string &id, const std::string &format,
                                     const std::string &title) {
    std::string slug = "at-b" + id;
    if (!title.empty()) slug += "-" + util::slugify(title, 50);
    return std::string(kBase) + "/work/download?id=" + id + "&type=" + format +
           "&trial=False&fileName=" + util::urlEncode(slug) + "&withoutImages=True";
}

// The site names shelves by path: /u/<login>/library/<state>, where state is
// reading | saved | finished | disliked. "/home/library" redirects to the canonical
// URL of the reading shelf, which tells us the base.
std::string shelfUrl(const std::string &base, const std::string &state) {
    if (state.empty() || state == "reading" || base.empty()) return base;
    return base + "/" + state;
}

bool AuthorToday::fetchLibrary(std::vector<Work> &works, std::string &err, bool network,
                               const std::string &state) {
    const std::string shelf = state.empty() ? "reading" : state;
    if (!network) {
        loadCachedLibrary(works, shelf);
        return !works.empty();
    }

    // 1) Make sure we know the canonical shelf URL: "/home/library" redirects to
    //    /u/<login>/library and tells us the base for every other shelf.
    if (cfg_.libraryBase.empty()) {
        HttpResult first = http_.get(std::string(kBase) + "/home/library");
        if (!first.ok()) {
            err = first.error.empty() ? ("HTTP " + std::to_string(first.status)) : first.error;
            log("library: " + err);
            loadCachedLibrary(works, shelf);
            return false;
        }
        if (!pageLooksLoggedIn(first)) {
            markAuthenticated(false);
            err = "Нужно войти в аккаунт author.today";
            log("library: not logged in (" + first.url + ")");
            loadCachedLibrary(works, shelf);
            return false;
        }
        size_t u = first.url.find("/u/");
        size_t lib = first.url.find("/library", u == std::string::npos ? 0 : u);
        if (u != std::string::npos && lib != std::string::npos) {
            cfg_.libraryBase = first.url.substr(u, lib + 8 - u);  // "/library" = 8 chars
        }
    }

    std::string base = cfg_.libraryBase;
    if (!base.empty() && base[0] == '/') base = std::string(kBase) + base;
    if (base.empty()) base = std::string(kBase) + "/home/library";

    // 2) Fetch the shelf page by page: the site shows 30 works per page and links the
    //    next one as "?page=N". The "all" shelf is a normal shelf with that name.
    const int kMaxPages = 10;
    std::vector<Work> parsed;
    HttpResult page;
    for (int number = 1; number <= kMaxPages; number++) {
        std::string url = shelfUrl(base, shelf);
        if (number > 1) url += "?page=" + std::to_string(number);
        page = http_.get(url);
        if (!page.ok()) {
            if (number == 1) {
                err = page.error.empty() ? ("HTTP " + std::to_string(page.status)) : page.error;
                log("library[" + shelf + "]: " + err);
                loadCachedLibrary(works, shelf);
                return false;
            }
            break;  // keep what we already have
        }
        if (!pageLooksLoggedIn(page)) {
            if (number == 1) {
                markAuthenticated(false);
                err = "Нужно войти в аккаунт author.today";
                log("library: not logged in (" + page.url + ")");
                loadCachedLibrary(works, shelf);
                return false;
            }
            break;
        }
        markAuthenticated(true);
        if (number == 1) util::writeFile(cfg_.libraryHtmlPath(), page.body);

        std::vector<Work> chunk;
        parseLibraryHtml(page.body, chunk);
        size_t added = 0;
        for (size_t i = 0; i < chunk.size(); i++) {
            bool seen = false;
            for (size_t k = 0; k < parsed.size(); k++) {
                if (parsed[k].id == chunk[i].id) {
                    seen = true;
                    break;
                }
            }
            if (seen) continue;
            if (chunk[i].state.empty()) chunk[i].state = shelf;
            parsed.push_back(chunk[i]);
            added++;
        }
        bool hasNext = page.body.find("?page=" + std::to_string(number + 1)) != std::string::npos;
        if (added == 0 || !hasNext) break;
    }

    applyDownloadMarks(parsed);
    works = parsed;
    saveLibrary(works, shelf);
    cfg_.libraryState = shelf;
    cfg_.lastSync = "обновлено только что";
    log("library[" + shelf + "]: " + std::to_string((int)works.size()) + " works, base=" +
        cfg_.libraryBase);
    return true;
}
void AuthorToday::applyDownloadMarks(std::vector<Work> &works) const {
    std::string marks;
    if (!util::readFile(cfg_.downloadedPath(), marks)) return;
    std::vector<std::string> lines = util::splitLines(marks);
    for (size_t i = 0; i < lines.size(); i++) {
        size_t tab = lines[i].find('\t');
        if (tab == std::string::npos) continue;
        std::string id = lines[i].substr(0, tab);
        std::string path = lines[i].substr(tab + 1);
        for (size_t k = 0; k < works.size(); k++) {
            if (works[k].id == id && util::fileExists(path)) works[k].localPath = path;
        }
    }
}

void AuthorToday::saveLibrary(const std::vector<Work> &works, const std::string &state) const {
    std::string data;
    for (size_t i = 0; i < works.size(); i++) {
        data += works[i].id + "\t" + works[i].title + "\t" + works[i].author + "\t" +
                works[i].state + "\t" + works[i].coverUrl + "\n";
    }
    util::writeFile(cfg_.libraryCachePath(state), data);
}

void AuthorToday::loadCachedLibrary(std::vector<Work> &works, const std::string &state) const {
    works.clear();
    std::string data;
    if (!util::readFile(cfg_.libraryCachePath(state), data)) return;
    std::vector<std::string> lines = util::splitLines(data);
    for (size_t i = 0; i < lines.size(); i++) {
        if (lines[i].empty()) continue;
        Work w;
        size_t t1 = lines[i].find('\t');
        if (t1 == std::string::npos) continue;
        w.id = lines[i].substr(0, t1);
        size_t t2 = lines[i].find('\t', t1 + 1);
        if (t2 == std::string::npos) {
            w.title = lines[i].substr(t1 + 1);
        } else {
            w.title = lines[i].substr(t1 + 1, t2 - t1 - 1);
            size_t t3 = lines[i].find('\t', t2 + 1);
            if (t3 == std::string::npos) {
                w.author = lines[i].substr(t2 + 1);
            } else {
                w.author = lines[i].substr(t2 + 1, t3 - t2 - 1);
                size_t t4 = lines[i].find('\t', t3 + 1);
                if (t4 == std::string::npos) {
                    w.state = lines[i].substr(t3 + 1);
                } else {
                    w.state = lines[i].substr(t3 + 1, t4 - t3 - 1);
                    w.coverUrl = lines[i].substr(t4 + 1);
                }
            }
        }
        if (w.state.empty()) w.state = state.empty() ? "reading" : state;
        works.push_back(w);
    }
}

void AuthorToday::rememberDownload(const std::string &id, const std::string &path) const {
    FILE *f = fopen(cfg_.downloadedPath().c_str(), "ab");
    if (!f) return;
    fprintf(f, "%s\t%s\n", id.c_str(), path.c_str());
    fclose(f);
}

std::string AuthorToday::booksFileName(const std::string &id, const std::string &title,
                                       const std::string &format, const std::string &serverFileName) {
    std::string slug = "at-b" + id;
    if (!title.empty()) slug += "-" + util::slugify(title, 50);

    std::string ext = format;
    std::string lowerName = util::toLowerAscii(serverFileName);
    if (util::endsWith(lowerName, ".fb2.zip")) ext = "fb2.zip";
    else if (util::endsWith(lowerName, ".fb2")) ext = "fb2";
    else if (util::endsWith(lowerName, ".epub")) ext = "epub";
    return slug + "." + ext;
}

bool AuthorToday::storeDownload(const std::string &tempPath, const std::string &id,
                                const std::string &title, const std::string &format,
                                const std::string &serverFileName, std::string &savedPath,
                                std::string &err) {
    FILE *probe = fopen(tempPath.c_str(), "rb");
    long size = 0;
    if (probe) {
        fseek(probe, 0, SEEK_END);
        size = ftell(probe);
        fclose(probe);
    }
    if (size <= 0) {
        remove(tempPath.c_str());
        err = "Сайт вернул пустой файл — попробуйте ещё раз";
        log("download gave an empty file");
        return false;
    }
    if (looksLikeHtml(tempPath)) {
        std::string head;
        util::readFile(tempPath, head);
        remove(tempPath.c_str());
        if (util::contains(head, "showLoginModal") || util::contains(head, "/account/login")) {
            err = "Сайт требует повторный вход — откройте «Вход» и авторизуйтесь";
        } else {
            err = "Сайт вернул страницу вместо файла (нет доступа к книге или нужна покупка)";
        }
        log("download returned html");
        return false;
    }

    std::string finalPath = cfg_.books + "/" + booksFileName(id, title, format, serverFileName);
    remove(finalPath.c_str());
    if (rename(tempPath.c_str(), finalPath.c_str()) != 0) {
        err = "Не удалось сохранить файл в " + cfg_.books;
        remove(tempPath.c_str());
        log(err);
        return false;
    }
    rememberDownload(id, finalPath);
    savedPath = finalPath;
    log("saved " + finalPath);
    return true;
}

// The site answers 200 with an empty body instead of a book when the work may only be
// read on the site (subscription) or was never purchased: there is no error page to
// parse, so the work page is asked for its own verdict.
std::string AuthorToday::noFileReason(const std::string &id) {
    HttpResult page = http_.get(std::string(kBase) + "/work/" + id);
    if (!page.ok()) return "Сайт не отдал файл — попробуйте ещё раз";
    // <buy-button params='{"price":…,"allowDownloads":false,"isPurchased":false,…}'>
    std::string params = page.body;
    size_t button = page.body.find("buy-button");
    if (button != std::string::npos) {
        size_t quote = page.body.find("params='", button);
        size_t quoteEnd = quote == std::string::npos ? std::string::npos
                                                     : page.body.find('\'', quote + 8);
        if (quoteEnd != std::string::npos) params = page.body.substr(quote + 8, quoteEnd - quote - 8);
    }
    bool allow = true;
    bool purchased = false;
    jsonBoolField(params, "allowDownloads", allow);
    jsonBoolField(params, "isPurchased", purchased);
    log(std::string("download reason: allowDownloads=") + (allow ? "true" : "false") +
        " isPurchased=" + (purchased ? "true" : "false"));
    if (!allow) {
        onlineOnly_ = true;  // the library will offer the built-in reader
        if (purchased) {
            return "Сайт не даёт скачать эту книгу: скачивание отключил автор (доступно только "
                   "чтение на сайте)";
        }
        return "Сайт не даёт скачать эту книгу: она не куплена на этом аккаунте и доступна "
               "только для чтения на сайте";
    }
    return "Сайт не отдал файл — попробуйте ещё раз";
}

bool AuthorToday::download(const Work &work, const std::string &format, std::string &savedPath,
                           std::string &err, const ProgressFn &progress) {
    std::string url = downloadUrl(work.id, format, work.title);
    std::string temp = cfg_.home + "/download.tmp";
    remove(temp.c_str());
    onlineOnly_ = false;

    log("download " + work.id + " (" + format + ")");
    HttpResult result = http_.download(url, temp, progress);
    if (!result.ok()) {
        err = result.error.empty() ? "HTTP " + std::to_string(result.status) : result.error;
        remove(temp.c_str());
        log("download failed: " + err);
        return false;
    }
    if (result.downloaded == 0) {
        remove(temp.c_str());
        err = noFileReason(work.id);
        log("download: empty body -> " + err);
        return false;
    }
    if (!storeDownload(temp, work.id, work.title, format, result.fileName, savedPath, err)) return false;
    log("downloaded " + util::formatBytes(result.downloaded));
    return true;
}

std::string AuthorToday::netCheck() {
    // Stage 1: the system resolver (what the firmware daemon uses for its own apps).
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *resolved = nullptr;
    int gai = getaddrinfo("author.today", "443", &hints, &resolved);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    long dnsMs = (t1.tv_sec - t0.tv_sec) * 1000L + (t1.tv_nsec - t0.tv_nsec) / 1000000L;
    if (resolved) freeaddrinfo(resolved);

    // Stage 2: TLS + HTTP through the same stack the app uses.
    HttpResult result = http_.get(std::string(kBase) + "/", 30);

    char buf[320];
    if (gai != 0) {
        snprintf(buf, sizeof(buf), "DNS нет: %s; HTTP: %s", gai_strerror(gai),
                 result.ok() ? "ok" : (result.error.empty() ? "ошибка" : result.error.c_str()));
        log(std::string("netcheck: ") + buf);
        return buf;
    }
    if (!result.ok()) {
        snprintf(buf, sizeof(buf), "DNS %.2f c; сбой: %s (tcp %.1f c, tls %.1f c)", dnsMs / 1000.0,
                 result.error.empty() ? "HTTP ошибка" : result.error.c_str(), result.connectTime,
                 result.tlsTime);
        log(std::string("netcheck failed: ") + buf);
        return buf;
    }
    snprintf(buf, sizeof(buf), "HTTP %ld, DNS %.2f c, tcp %.1f c, tls %.1f c", result.status,
             dnsMs / 1000.0, result.connectTime, result.tlsTime);
    log(std::string("netcheck ok: ") + buf);
    return buf;
}

namespace {
// End of the </div> that closes the div opened before `from` (nested divs counted).
size_t matchingDivEnd(const std::string &html, size_t from) {
    size_t depth = 1;
    size_t i = from;
    while (i < html.size()) {
        size_t open = html.find("<div", i);
        size_t close = html.find("</div>", i);
        if (close == std::string::npos) return std::string::npos;
        if (open != std::string::npos && open < close) {
            depth++;
            i = open + 4;
        } else {
            depth--;
            if (depth == 0) return close;
            i = close + 6;
        }
    }
    return std::string::npos;
}
}  // namespace

// The real work page has:
//   <div><span>Цикл: </span><a href="/work/series/52680">Межевик</a><span>&nbsp;#1</span></div>
//   <div class="card-description" ...><div class="rich-content rich-text-content">…</div>
void AuthorToday::parseWorkPage(const std::string &html, WorkInfo &info) {
    info = WorkInfo();
    size_t cycle = html.find("Цикл:");
    if (cycle != std::string::npos) {
        size_t link = html.find("/work/series/", cycle);
        if (link != std::string::npos && link - cycle < 600) {
            size_t a = html.rfind("<a", link);
            if (a != std::string::npos) {
                std::string title = anchorText(html, a, 200);
                info.series = util::trim(title);
            }
            size_t close = html.find("</a>", link);
            if (close != std::string::npos) {
                size_t hash = html.find('#', close);
                if (hash != std::string::npos && hash - close < 200) {
                    size_t k = hash + 1;
                    int n = 0;
                    while (k < html.size() && html[k] >= '0' && html[k] <= '9') {
                        n = n * 10 + (html[k] - '0');
                        k++;
                    }
                    info.seriesOrder = n;
                }
            }
        }
    }
    size_t desc = html.find("card-description");
    if (desc != std::string::npos) {
        size_t rich = html.find("rich-content", desc);
        if (rich != std::string::npos && rich - desc < 2000) {
            size_t openEnd = html.find('>', rich);
            if (openEnd != std::string::npos) {
                size_t close = matchingDivEnd(html, openEnd + 1);
                if (close != std::string::npos) {
                    std::string block = html.substr(openEnd + 1, close - openEnd - 1);
                    info.annotation = util::trim(reader::htmlToText(block));
                }
            }
        }
    }
}

std::string AuthorToday::seriesLine(const WorkInfo &info) {
    if (info.series.empty()) return "";
    std::string line = "Цикл: " + info.series;
    if (info.seriesOrder > 0) line += " #" + std::to_string(info.seriesOrder);
    return line;
}

bool AuthorToday::loadCachedWorkInfo(const std::string &workId, WorkInfo &info) const {
    info = WorkInfo();
    if (workId.empty()) return false;
    std::string data;
    if (!util::readFile(cfg_.infoPath(workId), data)) return false;
    size_t nl1 = data.find('\n');
    if (nl1 == std::string::npos) return false;
    size_t nl2 = data.find('\n', nl1 + 1);
    if (nl2 == std::string::npos) return false;
    info.series = data.substr(0, nl1);
    info.seriesOrder = std::atoi(data.substr(nl1 + 1, nl2 - nl1 - 1).c_str());
    info.annotation = data.substr(nl2 + 1);
    while (!info.annotation.empty() && info.annotation[info.annotation.size() - 1] == '\n')
        info.annotation.erase(info.annotation.size() - 1);
    return !info.empty();
}

bool AuthorToday::fetchWorkInfo(const std::string &workId, WorkInfo &info, std::string &err) {
    if (workId.empty()) {
        err = "нет id книги";
        return false;
    }
    if (loadCachedWorkInfo(workId, info)) return true;
    HttpResult page = http_.get(std::string(kBase) + "/work/" + workId, 30);
    if (!page.ok()) {
        err = page.error.empty() ? ("HTTP " + std::to_string(page.status)) : page.error;
        log("info " + workId + ": " + err);
        return false;
    }
    parseWorkPage(page.body, info);
    if (info.empty()) {
        err = "на странице нет аннотации";
        log("info " + workId + ": " + err);
        return false;
    }
    std::string cleanSeries = info.series;
    for (size_t i = 0; i < cleanSeries.size(); i++) {
        if (cleanSeries[i] == '\n' || cleanSeries[i] == '\t' || cleanSeries[i] == '\r')
            cleanSeries[i] = ' ';
    }
    util::makeDirs(cfg_.infoDir());
    util::writeFile(cfg_.infoPath(workId),
                    cleanSeries + "\n" + std::to_string(info.seriesOrder) + "\n" + info.annotation);
    log("info " + workId + ": series '" + info.series + "' #" + std::to_string(info.seriesOrder) +
        ", annotation " + std::to_string(info.annotation.size()) + " chars");
    return true;
}

bool AuthorToday::resolveWorkId(const std::string &id, Work &out, std::string &err) {
    HttpResult page = http_.get(std::string(kBase) + "/work/" + id);
    if (!page.ok()) {
        err = page.error.empty() ? ("HTTP " + std::to_string(page.status)) : page.error;
        return false;
    }
    out.id = id;
    size_t titlePos = util::findCI(page.body, "<title>");
    if (titlePos != std::string::npos) {
        size_t end = page.body.find("</title>", titlePos);
        if (end != std::string::npos) {
            std::string title = util::collapseSpaces(util::stripTags(page.body.substr(titlePos, end - titlePos)));
            size_t bar = title.rfind(" - ");
            if (bar != std::string::npos) title = title.substr(0, bar);
            out.title = title;
        }
    }
    if (out.title.empty()) out.title = "Работа " + id;
    return true;
}

bool AuthorToday::parseLibraryState(const std::string &html, const std::string &workId,
                                    std::string &state) {
    if (workId.empty()) return false;
    size_t at = html.find("data-work-id=\"" + workId + "\"");
    if (at == std::string::npos) at = html.find("\"id\":" + workId);
    if (at == std::string::npos) return false;
    size_t end = at + 800;
    if (end > html.size()) end = html.size();
    std::string window = html.substr(at, end - at);
    size_t pos = window.find("\"state\":\"");
    if (pos == std::string::npos) return false;
    pos += 9;  // strlen("\"state\":\"")
    size_t close = window.find('"', pos);
    if (close == std::string::npos) return false;
    state = window.substr(pos, close - pos);
    return !state.empty();
}

bool AuthorToday::updateLibraryState(const std::string &workId, const std::string &state,
                                     std::string &err) {
    if (workId.empty() || state.empty()) {
        err = "пустой запрос статуса";
        return false;
    }
    // The endpoint is the site's own AJAX call: it needs a fresh antiforgery token
    // from any authenticated page.
    HttpResult page = http_.get(std::string(kBase) + "/home/library");
    if (!page.ok()) {
        err = page.error.empty() ? ("HTTP " + std::to_string(page.status)) : page.error;
        log("state: library page: " + err);
        return false;
    }
    std::string token;
    inputValue(page.body, "__RequestVerificationToken", token);

    bool numeric = true;
    for (size_t i = 0; i < workId.size(); i++) {
        if (workId[i] < '0' || workId[i] > '9') numeric = false;
    }
    std::string json = "{\"ids\":[" + (numeric ? workId : ("\"" + workId + "\"")) +
                       "],\"state\":\"" + state + "\"}";
    HttpResult response = http_.postJson(std::string(kBase) + "/work/updateLibrary", json,
                                         std::string(kBase) + "/work/" + workId, token);
    if (!response.ok()) {
        err = response.error.empty() ? ("HTTP " + std::to_string(response.status)) : response.error;
        log("state: POST failed: " + err);
        return false;
    }
    bool success = false;
    if (!jsonBoolField(response.body, "isSuccessful", success) || !success) {
        std::string message = jsonFirstMessage(response.body);
        err = message.empty() ? "Сайт не подтвердил смену статуса" : message;
        log("state: rejected: " + err);
        return false;
    }
    log("state: " + workId + " -> " + state);
    return true;
}

// ------------------------------------------------------------- online reading

bool AuthorToday::fetchReaderBook(const std::string &workId, ReaderBook &book, std::string &err) {
    HttpResult page = http_.get(std::string(kBase) + "/reader/" + workId);
    if (!page.ok()) {
        err = page.error.empty() ? ("HTTP " + std::to_string(page.status)) : page.error;
        log("reader page: " + err);
        return false;
    }
    util::writeFile(cfg_.file("reader.html"), page.body);  // kept for debugging, like library.html

    if (!reader::parseBookPage(page.body, book)) {
        err = "Сайт не отдал оглавление: похоже, книга недоступна для чтения этому аккаунту";
        log("reader: no chapter list (" + page.url + ")");
        return false;
    }
    book.workId = workId;
    if (book.userId.empty()) {
        err = "Сайт не прислал идентификатор пользователя — без него текст главы не расшифровать";
        log("reader: no userId on the page");
        return false;
    }
    log("reader: " + workId + ", chapters=" + std::to_string(book.chapters.size()) +
        ", userId=" + book.userId);
    return true;
}

bool AuthorToday::hasCachedChapter(const ReaderBook &book, const std::string &chapterId) const {
    std::string text;
    return util::readFile(cfg_.chapterPath(book.workId, chapterId), text) && !text.empty();
}

bool AuthorToday::fetchReaderChapter(const ReaderBook &book, const std::string &chapterId,
                                     std::string &text, std::string &err) {
    text.clear();
    std::string cachePath = cfg_.chapterPath(book.workId, chapterId);
    if (util::readFile(cachePath, text) && !text.empty()) {
        log("chapter " + chapterId + ": from cache");
        return true;
    }

    HttpResult response = http_.get(std::string(kBase) + "/reader/" + book.workId +
                                    "/chapter?id=" + chapterId);
    if (!response.ok()) {
        err = response.error.empty() ? ("HTTP " + std::to_string(response.status)) : response.error;
        log("chapter " + chapterId + ": " + err);
        return false;
    }

    bool successful = false;
    if (!jsonBoolField(response.body, "isSuccessful", successful) || !successful) {
        err = readerAccessMessage(reader::firstMessage(response.body));
        log("chapter " + chapterId + ": " + err);
        return false;
    }
    if (response.readerSecret.empty()) {
        err = "Сайт не прислал ключ для текста главы";
        log("chapter " + chapterId + ": no Reader-Secret header");
        return false;
    }

    std::string html = reader::decodeChapter(response.body, response.readerSecret, book.userId);
    text = reader::htmlToText(html);
    if (text.empty()) {
        err = "Сайт прислал пустую главу";
        log("chapter " + chapterId + ": empty text after decoding");
        return false;
    }

    util::makeDirs(cfg_.chaptersDir());
    util::writeFile(cachePath, text);
    log("chapter " + chapterId + ": " + std::to_string(text.size()) + " bytes, cached");
    return true;
}

bool AuthorToday::fetchCover(const Work &work, std::string &err) {
    if (work.id.empty() || work.coverUrl.empty()) {
        err = "нет ссылки на обложку";
        return false;
    }
    const std::string path = cfg_.coverPath(work.id);
    if (util::fileExists(path)) return true;

    // The site gives absolute URLs; relative ones (tests, alternative layouts) are
    // resolved against the base.
    std::string url = work.coverUrl;
    if (!url.empty() && url[0] == '/') url = std::string(kBase) + url;
    HttpResult image = http_.get(url, 30);
    if (!image.ok()) {
        err = image.error.empty() ? ("HTTP " + std::to_string(image.status)) : image.error;
        log("cover " + work.id + ": " + err);
        return false;
    }
    const unsigned char *raw = (const unsigned char *)image.body.data();
    bool jpeg = image.body.size() > 3 && raw[0] == 0xFF && raw[1] == 0xD8;
    bool png = image.body.size() > 8 && raw[0] == 0x89 && raw[1] == 'P' && raw[2] == 'N';
    if (!jpeg && !png) {
        err = "ответ не картинка";
        log("cover " + work.id + ": " + err);
        return false;
    }
    util::makeDirs(cfg_.coversDir());
    if (!util::writeFile(path, image.body)) {
        err = "не удалось записать файл";
        log("cover " + work.id + ": " + err);
        return false;
    }
    log("cover " + work.id + ": " + std::to_string((int)image.body.size()) + " bytes");
    return true;
}

// The site's own reader posts wId/cId/wp/cp/sId to its stats service; doing the same
// keeps the browser position in sync with what was read on the reader.
bool AuthorToday::reportReadingProgress(const ReaderBook &book, const std::string &chapterId,
                                        double chapterPercent, double workPercent) {
    if (book.sessionId.empty() || book.workId.empty() || chapterId.empty()) return false;
    char percents[96];
    snprintf(percents, sizeof(percents), "&wp=%.2f&cp=%.2f", workPercent, chapterPercent);
    std::string url = std::string(kBase) + "/st/v1/reader/update-progress?wId=" + book.workId +
                      "&cId=" + chapterId + percents + "&sId=" + util::urlEncode(book.sessionId) +
                      "&aa=false";
    HttpResult result = http_.post(url, "", 20);
    if (!result.ok()) {
        log("reader progress: " + (result.error.empty() ? "HTTP " + std::to_string(result.status)
                                                        : result.error));
        return false;
    }
    log("reader progress: chapter " + chapterId + " " + std::to_string((int)chapterPercent) +
        "%, book " + std::to_string((int)workPercent) + "%");
    return true;
}
