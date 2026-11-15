// Thin libcurl wrapper: one reused handle, persistent cookie jar, HTTPS.
#pragma once

#include <functional>
#include <string>

struct HttpResult {
    long status = 0;
    std::string body;        // filled by get()/post()
    std::string error;       // transport/parse errors
    std::string url;         // final URL after redirects (CURLINFO_EFFECTIVE_URL)
    std::string contentType;
    std::string fileName;    // from Content-Disposition, if any
    std::string readerSecret;  // "Reader-Secret": one half of the chapter text key
    long long downloaded = 0;
    double dnsTime = -1;     // seconds, from curl (0 when we resolved via libc)
    double connectTime = -1;
    double tlsTime = -1;

    bool ok() const { return error.empty() && status >= 200 && status < 300; }
};

typedef std::function<void(long long done, long long total)> ProgressFn;

class Http {
public:
    Http();
    ~Http();

    // cookiePath is used both as CURLOPT_COOKIEFILE and CURLOPT_COOKIEJAR so the
    // session survives app restarts (RememberMe cookie from author.today).
    void configure(const std::string &cookiePath, const std::string &userAgent);
    void setInsecureTls(bool insecure) { insecure_ = insecure; }
    void clearCookies();

    // Cookie state. curl writes the jar only when the handle is destroyed, which
    // may never happen on a reader (the app is killed, not closed), so the app
    // flushes the jar itself once a session is established.
    void flushCookies();

    HttpResult get(const std::string &url, int timeoutSec = 40);
    HttpResult post(const std::string &url, const std::string &formBody, int timeoutSec = 40);
    // JSON POST with RequestVerificationToken/Referer headers (site's AJAX endpoints).
    HttpResult postJson(const std::string &url, const std::string &json,
                        const std::string &referer = "", const std::string &token = "",
                        int timeoutSec = 40);
    HttpResult download(const std::string &url, const std::string &destPath,
                        const ProgressFn &progress, int timeoutSec = 600);

private:
    void *curl_ = nullptr;   // CURL*, hidden to keep curl.h out of this header
    void *resolve_ = nullptr;  // curl_slist with CURLOPT_RESOLVE entries
    std::string cookiePath_;
    std::string userAgent_;
    std::string caFile_;
    bool insecure_ = false;
    bool initialized_ = false;
    // The firmware's libcurl already knows its own CA store and rejects an explicit
    // CURLOPT_CAINFO (curl 77 "problem with the SSL CA cert"), so the bundle shipped
    // next to the app is only tried after a certificate error, and undone if that
    // attempt fails too.
    bool useCaFile_ = false;
    bool caFileProvenBroken_ = false;

    void applyCommon(const std::string &url);
    bool shouldRetryWithCaFile(int curlCode) const;
};
