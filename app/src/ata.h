// author.today protocol: login, "my library" listing, book download.
#pragma once

#include <string>
#include <vector>

#include "config.h"
#include "http.h"
#include "reader.h"

struct Work {
    std::string id;
    std::string title;
    std::string author;
    std::string state;       // library shelf: reading / saved / finished / disliked / none
    std::string coverUrl;    // absolute cover image URL from the library card
    std::string localPath;   // non-empty when the book is already on the device
    bool downloaded() const { return !localPath.empty(); }
};

// Work page data beyond the library card: the cycle and the annotation.
struct WorkInfo {
    std::string series;      // cycle title ("Межевик"), empty when not in a cycle
    int seriesOrder = 0;     // number inside the cycle (0 when unknown)
    std::string annotation;  // plain text, paragraphs separated by "\n\n"
    bool empty() const { return series.empty() && annotation.empty(); }
};

class AuthorToday {
public:
    static const char *baseUrl();

    void setup(const Config &cfg);
    // True when a session was established in this run or a cookie jar is on disk.
    bool hasCookies() const;

    // Returns true when the session is active afterwards.
    bool login(const std::string &user, const std::string &password, const std::string &code,
               std::string &err);
    bool checkSession(std::string &userName);
    void logout();

    // Parses /home/library. Falls back to the cached list when the network fails.
    // state is the library shelf: reading (default) | saved | finished | disliked.
    bool fetchLibrary(std::vector<Work> &works, std::string &err, bool network,
                      const std::string &state = "reading");
    void loadCachedLibrary(std::vector<Work> &works, const std::string &state = "reading") const;
    void saveLibrary(const std::vector<Work> &works, const std::string &state = "reading") const;

    // Marks works that already have a file on the device (downloaded.tsv).
    void applyDownloadMarks(std::vector<Work> &works) const;

    // Pure helpers, exposed so they can be tested on a normal PC.
    static void parseLibraryHtml(const std::string &html, std::vector<Work> &works);
    // Session detection for a fetched /home/library page (URL + markup).
    static bool pageLooksLoggedIn(const HttpResult &page);
    // "Моя библиотека / Имя Фамилия" (mobile) or "Имя @id1 - Библиотека" (desktop).
    static std::string extractUserName(const std::string &html);
    static std::string downloadUrl(const std::string &id, const std::string &format,
                                   const std::string &title);
    static std::string booksFileName(const std::string &id, const std::string &title,
                                     const std::string &format,
                                     const std::string &serverFileName);

    // Moves an already fetched file into the books dir (HTML error pages are rejected).
    bool storeDownload(const std::string &tempPath, const std::string &id,
                       const std::string &title, const std::string &format,
                       const std::string &serverFileName, std::string &savedPath,
                       std::string &err);

    // Downloads one work, returns final path on the device.
    bool download(const Work &work, const std::string &format, std::string &savedPath,
                  std::string &err, const ProgressFn &progress);

    // True when the last download() was refused because the site only allows
    // reading the work online (the author disabled downloading) - the library then
    // offers the built-in reader instead.
    bool lastDownloadNeedsOnline() const { return onlineOnly_; }

    // Online reading through the site's own reader:
    //   GET /reader/<workId>            -> chapter list, title, user id
    //   GET /reader/<workId>/chapter?id -> obfuscated chapter text (decoded here)
    // Chapter text is cached on disk, so a chapter already read works offline.
    bool fetchReaderBook(const std::string &workId, ReaderBook &book, std::string &err);
    bool fetchReaderChapter(const ReaderBook &book, const std::string &chapterId,
                            std::string &text, std::string &err);
    // True when the chapter is already on disk, so opening it needs no network.
    bool hasCachedChapter(const ReaderBook &book, const std::string &chapterId) const;
    // Downloads a book cover (JPEG/PNG) into the cache; true if it is on disk now.
    bool fetchCover(const Work &work, std::string &err);
    // Reports the position to the site's stats service (POST /st/v1/reader/update-progress)
    // so the browser continues from the same place. Best effort, no UI.
    bool reportReadingProgress(const ReaderBook &book, const std::string &chapterId,
                               double chapterPercent, double workPercent);

    // For the "add by id" flow: fetches the work page and fills title/author.
    bool resolveWorkId(const std::string &id, Work &out, std::string &err);

    // Work page (public): cycle title/number and annotation. Cached on disk.
    bool fetchWorkInfo(const std::string &workId, WorkInfo &info, std::string &err);
    bool loadCachedWorkInfo(const std::string &workId, WorkInfo &info) const;
    static void parseWorkPage(const std::string &html, WorkInfo &info);
    // "Цикл: Межевик #1" or "" when the work has no cycle.
    static std::string seriesLine(const WorkInfo &info);

    // Reading status in the user's library ("reading", "finished", "None", ...).
    // POST work/updateLibrary with the page's antiforgery token, like the site's AJAX.
    bool updateLibraryState(const std::string &workId, const std::string &state,
                            std::string &err);
    // Reads data-work="{...,"state":"..."}" (or "id":N) from a library page.
    static bool parseLibraryState(const std::string &html, const std::string &workId,
                                  std::string &state);

    // Diagnostics screen: one cheap request to the site, human readable result.
    std::string netCheck();

    const std::string &lastError() const { return lastError_; }

private:
    Config cfg_;
    Http http_;
    std::string lastError_;
    bool authenticated_ = false;   // a session cookie is in the handle right now
    bool onlineOnly_ = false;      // last download refusal was "reading only"

    std::string absolute(const std::string &path) const;
    void log(const std::string &line) const;
    void rememberDownload(const std::string &id, const std::string &path) const;
    void markAuthenticated(bool value);
    // Empty body instead of a book: asks the work page why (subscription, no purchase).
    std::string noFileReason(const std::string &id);
};
