#include "ata.h"

#include <cstdio>
#include <ctime>

#include "util.h"

namespace {

const char *kBase = "https://author.today";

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

std::string extractUserName(const std::string &html) {
    // The account menu links to /u/<login> and shows its title next to the avatar.
    size_t pos = html.find("href=\"/u/");
    if (pos == std::string::npos) return "";
    size_t start = html.rfind('<', pos);
    if (start == std::string::npos) return "";
    std::string text = anchorText(html, start, 120);
    return text;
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

bool AuthorToday::hasCookies() const { return util::fileExists(cfg_.cookiesPath()); }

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
    bool loggedIn = !util::contains(page.body, "showLoginModal");
    if (loggedIn) userName = extractUserName(page.body);
    log(std::string("session: ") + (loggedIn ? "logged in" : "anonymous"));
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

    std::string name;
    if (checkSession(name)) {
        log("login ok for " + user);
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
    http_.clearCookies();
    log("logout");
}

bool AuthorToday::fetchLibrary(std::vector<Work> &works, std::string &err, bool network) {
    if (!network) {
        loadCachedLibrary(works);
        return !works.empty();
    }
    HttpResult page = http_.get(std::string(kBase) + "/home/library");
    if (!page.ok()) {
        err = page.error.empty() ? ("HTTP " + std::to_string(page.status)) : page.error;
        log("library: " + err);
        loadCachedLibrary(works);
        return false;
    }
    if (util::contains(page.body, "showLoginModal")) {
        err = "Нужно войти в аккаунт author.today";
        loadCachedLibrary(works);
        return false;
    }
    util::writeFile(cfg_.libraryHtmlPath(), page.body);

    std::vector<Work> parsed;
    std::vector<std::string> seen;
    size_t pos = 0;
    while ((pos = page.body.find("href=\"/work/", pos)) != std::string::npos) {
        size_t idStart = pos + 12;  // strlen("href=\"/work/")
        size_t idEnd = idStart;
        while (idEnd < page.body.size() && page.body[idEnd] >= '0' && page.body[idEnd] <= '9') idEnd++;
        std::string id = page.body.substr(idStart, idEnd - idStart);
        size_t anchor = page.body.rfind('<', pos);
        if (id.empty() || anchor == std::string::npos) {
            pos = idEnd;
            continue;
        }
        bool duplicate = false;
        for (size_t i = 0; i < seen.size(); i++) {
            if (seen[i] == id) { duplicate = true; break; }
        }
        if (duplicate) {
            pos = idEnd;
            continue;
        }
        Work w;
        w.id = id;
        w.title = anchorText(page.body, anchor, 300);
        // Author link is usually placed right after the title.
        size_t authorPos = page.body.find("href=\"/u/", idEnd);
        if (authorPos != std::string::npos && authorPos - idEnd < 4000) {
            size_t authorAnchor = page.body.rfind('<', authorPos);
            if (authorAnchor != std::string::npos) w.author = anchorText(page.body, authorAnchor, 120);
        }
        if (w.title.empty()) w.title = "Работа " + id;
        seen.push_back(id);
        parsed.push_back(w);
        pos = idEnd;
    }

    if (parsed.empty()) {
        err = "В списке библиотеки не найдено книг";
        loadCachedLibrary(works);
        return false;
    }

    // Restore download marks.
    std::string marks;
    if (util::readFile(cfg_.downloadedPath(), marks)) {
        std::vector<std::string> lines = util::splitLines(marks);
        for (size_t i = 0; i < lines.size(); i++) {
            size_t tab = lines[i].find('\t');
            if (tab == std::string::npos) continue;
            std::string id = lines[i].substr(0, tab);
            std::string path = lines[i].substr(tab + 1);
            for (size_t k = 0; k < parsed.size(); k++) {
                if (parsed[k].id == id && util::fileExists(path)) parsed[k].localPath = path;
            }
        }
    }

    works = parsed;
    saveLibrary(works);
    cfg_.lastSync = "обновлено только что";
    return true;
}

void AuthorToday::saveLibrary(const std::vector<Work> &works) const {
    std::string data;
    for (size_t i = 0; i < works.size(); i++) {
        data += works[i].id + "\t" + works[i].title + "\t" + works[i].author + "\n";
    }
    util::writeFile(cfg_.libraryCachePath(), data);
}

void AuthorToday::loadCachedLibrary(std::vector<Work> &works) const {
    works.clear();
    std::string data;
    if (!util::readFile(cfg_.libraryCachePath(), data)) return;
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
            w.author = lines[i].substr(t2 + 1);
        }
        works.push_back(w);
    }
}

void AuthorToday::rememberDownload(const std::string &id, const std::string &path) const {
    FILE *f = fopen(cfg_.downloadedPath().c_str(), "ab");
    if (!f) return;
    fprintf(f, "%s\t%s\n", id.c_str(), path.c_str());
    fclose(f);
}

bool AuthorToday::download(const Work &work, const std::string &format, std::string &savedPath,
                           std::string &err, const ProgressFn &progress) {
    std::string slug = "at-b" + work.id;
    if (!work.title.empty()) slug += "-" + util::slugify(work.title, 50);

    std::string url = std::string(kBase) + "/work/download?id=" + work.id + "&type=" + format +
                      "&trial=False&fileName=" + util::urlEncode(slug) + "&withoutImages=True";
    std::string temp = cfg_.home + "/download.tmp";
    remove(temp.c_str());

    log("download " + work.id + " (" + format + ")");
    HttpResult result = http_.download(url, temp, progress);
    if (!result.ok()) {
        err = result.error.empty() ? "HTTP " + std::to_string(result.status) : result.error;
        remove(temp.c_str());
        log("download failed: " + err);
        return false;
    }
    if (looksLikeHtml(temp)) {
        std::string head;
        util::readFile(temp, head);
        remove(temp.c_str());
        if (util::contains(head, "showLoginModal") || util::contains(head, "/account/login")) {
            err = "Сайт требует повторный вход — откройте «Вход» и авторизуйтесь";
        } else {
            err = "Сайт вернул страницу вместо файла (нет доступа к книге или нужна покупка)";
        }
        log("download returned html");
        return false;
    }

    std::string ext = format;
    std::string lowerName = util::toLowerAscii(result.fileName);
    if (util::endsWith(lowerName, ".fb2") || util::endsWith(lowerName, ".fb2.zip")) ext = "fb2";
    else if (util::endsWith(lowerName, ".epub")) ext = "epub";

    std::string finalPath = cfg_.books + "/" + slug + "." + ext;
    remove(finalPath.c_str());
    if (rename(temp.c_str(), finalPath.c_str()) != 0) {
        err = "Не удалось сохранить файл в " + cfg_.books;
        remove(temp.c_str());
        log(err);
        return false;
    }
    rememberDownload(work.id, finalPath);
    savedPath = finalPath;
    log("saved " + finalPath + " (" + util::formatBytes(result.downloaded) + ")");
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
