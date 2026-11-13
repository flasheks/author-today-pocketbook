// author.today protocol: login, "my library" listing, book download.
#pragma once

#include <string>
#include <vector>

#include "config.h"
#include "http.h"

struct Work {
    std::string id;
    std::string title;
    std::string author;
    std::string localPath;   // non-empty when the book is already on the device
    bool downloaded() const { return !localPath.empty(); }
};

class AuthorToday {
public:
    static const char *baseUrl();

    void setup(const Config &cfg);
    bool hasCookies() const;

    // Returns true when the session is active afterwards.
    bool login(const std::string &user, const std::string &password, const std::string &code,
               std::string &err);
    bool checkSession(std::string &userName);
    void logout();

    // Parses /home/library. Falls back to the cached list when the network fails.
    bool fetchLibrary(std::vector<Work> &works, std::string &err, bool network);
    void loadCachedLibrary(std::vector<Work> &works) const;
    void saveLibrary(const std::vector<Work> &works) const;

    // Marks works that already have a file on the device (downloaded.tsv).
    void applyDownloadMarks(std::vector<Work> &works) const;

    // Pure helpers, exposed so they can be tested on a normal PC.
    static void parseLibraryHtml(const std::string &html, std::vector<Work> &works);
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

    // For the "add by id" flow: fetches the work page and fills title/author.
    bool resolveWorkId(const std::string &id, Work &out, std::string &err);

    // Diagnostics screen: one cheap request to the site, human readable result.
    std::string netCheck();

    const std::string &lastError() const { return lastError_; }

private:
    Config cfg_;
    Http http_;
    std::string lastError_;

    std::string absolute(const std::string &path) const;
    void log(const std::string &line) const;
    void rememberDownload(const std::string &id, const std::string &path) const;
};
