#include "http.h"

#include <curl/curl.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include <cstdio>
#include <cstring>
#include <ctime>

#include "util.h"

namespace {

const char *kUserAgentDefault =
    "Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
    "AuthorTodayPB/1.0";

// CA handling: our OpenSSL was built with PocketBook's own CA path compiled in
// (/ebrmain/share/ssl/certs), which firmware 6.10 may not have, so we ship a bundle
// and pass it explicitly. With the firmware's own libcurl CAINFO is unnecessary
// (overriding it there used to break with curl error 77) — hence the candidate list
// in the constructor instead of a hardcoded path.

size_t writeToString(char *ptr, size_t size, size_t nmemb, void *userdata) {
    std::string *out = static_cast<std::string *>(userdata);
    out->append(ptr, size * nmemb);
    return size * nmemb;
}

size_t writeToFile(char *ptr, size_t size, size_t nmemb, void *userdata) {
    FILE *f = static_cast<FILE *>(userdata);
    return fwrite(ptr, size, nmemb, f);
}

struct HeaderSink {
    HttpResult *result;
};

size_t readHeader(char *buffer, size_t size, size_t nitems, void *userdata) {
    HeaderSink *sink = static_cast<HeaderSink *>(userdata);
    if (!sink || !sink->result) return size * nitems;
    std::string line(buffer, size * nitems);
    std::string lower = util::toLowerAscii(line);
    if (util::startsWith(lower, "content-type:")) {
        sink->result->contentType = util::trim(line.substr(13));
    } else if (util::startsWith(lower, "reader-secret:")) {
        // The reader answers with the key half for the XOR-protected chapter text.
        sink->result->readerSecret = util::trim(line.substr(14));
    } else if (util::startsWith(lower, "content-disposition:")) {
        size_t fn = lower.find("filename=");
        if (fn != std::string::npos) {
            std::string value = util::trim(line.substr(fn + 9));
            if (!value.empty() && value[0] == '"') {
                size_t end = value.find('"', 1);
                value = value.substr(1, end == std::string::npos ? std::string::npos : end - 1);
            }
            // RFC 5987 form: filename*=UTF-8''name
            size_t star = value.find("''");
            if (util::startsWith(util::toLowerAscii(value), "utf-8") && star != std::string::npos) {
                value = util::urlDecode(value.substr(star + 2));
            }
            sink->result->fileName = value;
        }
    }
    return size * nitems;
}

struct ProgressSink {
    ProgressFn fn;
    time_t lastCall;
};

int onProgress(void *clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
    ProgressSink *sink = static_cast<ProgressSink *>(clientp);
    if (!sink || !sink->fn) return 0;
    time_t now = time(nullptr);
    if (now == sink->lastCall && dltotal > 0 && dlnow < dltotal) return 0;
    sink->lastCall = now;
    sink->fn((long long)dlnow, (long long)dltotal);
    return 0;
}

void initCurlOnce() {
    static bool done = false;
    if (!done) {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        done = true;
    }
}

// Where the request actually ended up after redirects. The library page moved to
// /u/<id>/library, so the final URL is how the app tells a real session from the
// public "собери свою библиотеку" page.
void rememberEffectiveUrl(CURL *c, HttpResult &result) {
    char *url = nullptr;
    if (curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &url) == CURLE_OK && url) result.url = url;
}

// PocketBook's networking is managed by the firmware daemon and the system
// resolver; the c-ares inside the SDK's libcurl reads /etc/resolv.conf, which on
// firmware 6.10 may not exist. So we resolve with libc and hand the address to
// curl via CURLOPT_RESOLVE.
std::string resolveIPv4(const std::string &host) {
    if (host.empty()) return "";
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) {
        if (res) freeaddrinfo(res);
        return "";
    }
    char ip[64] = {0};
    struct sockaddr_in *sa = (struct sockaddr_in *)res->ai_addr;
    if (sa && inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof(ip)) == nullptr) ip[0] = 0;
    freeaddrinfo(res);
    return ip;
}

// Turns libcurl codes into something a reader user can act on.
std::string friendlyCurlError(CURLcode rc) {
    if (rc == CURLE_COULDNT_RESOLVE_HOST) return "нет сети или DNS — проверьте Wi-Fi";
    if (rc == CURLE_COULDNT_CONNECT) return "не удалось подключиться — проверьте Wi-Fi";
    if (rc == CURLE_OPERATION_TIMEDOUT) return "таймаут сети";
    if (rc == CURLE_SSL_CONNECT_ERROR) return "TLS: ошибка соединения";
    if (rc == CURLE_PEER_FAILED_VERIFICATION)
        return "TLS: сертификат не проверен — включите «Непроверенный сертификат» в настройках";
    if (rc == CURLE_SSL_CACERT_BADFILE)
        return "TLS: прошивка не приняла CA-файл — включите «Непроверенный сертификат» в настройках";
    if (rc == CURLE_SEND_ERROR || rc == CURLE_RECV_ERROR) return "соединение оборвалось";
    return std::string(curl_easy_strerror(rc)) + " (код " + std::to_string((int)rc) + ")";
}

} // namespace

Http::Http() {
    initCurlOnce();
    curl_ = curl_easy_init();
    userAgent_ = kUserAgentDefault;

    // The firmware's libcurl is built with a CA store of its own and works with it,
    // but rejects anything passed through CURLOPT_CAINFO with curl error 77
    // ("problem with the SSL CA cert"). On devices where the opposite is true (the
    // SDK's OpenSSL lost its compiled-in path, e.g. the PORTABLE build on 6.10) a
    // bundle is shipped next to the app; it is only used after a certificate error,
    // see shouldRetryWithCaFile().
    const char *candidates[] = {
        getenv("AT_CA_BUNDLE"),
        "/mnt/ext1/system/lib/author.today/ca-bundle.crt",
        "/mnt/ext1/system/author.today/ca-bundle.crt",
        "/ebrmain/share/ssl/certs/ca-certificates.crt",
        "/etc/ssl/certs/ca-certificates.crt",
        "/mnt/secure/ssl/certs/ca-certificates.crt",
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        if (candidates[i] && candidates[i][0] && util::fileExists(candidates[i])) {
            caFile_ = candidates[i];
            break;
        }
    }
}

// A certificate error means the built-in CA store is unusable here; then (and only
// then) the shipped bundle is worth a second attempt.
bool Http::shouldRetryWithCaFile(int curlCode) const {
    if (useCaFile_ || caFileProvenBroken_ || caFile_.empty()) return false;
    return curlCode == CURLE_PEER_FAILED_VERIFICATION || curlCode == CURLE_SSL_CACERT_BADFILE;
}

Http::~Http() {
    if (curl_) curl_easy_cleanup(static_cast<CURL *>(curl_));
    if (resolve_) curl_slist_free_all(static_cast<struct curl_slist *>(resolve_));
}

void Http::configure(const std::string &cookiePath, const std::string &userAgent) {
    cookiePath_ = cookiePath;
    if (!userAgent.empty()) userAgent_ = userAgent;
}

void Http::clearCookies() {
    if (curl_) curl_easy_setopt(static_cast<CURL *>(curl_), CURLOPT_COOKIELIST, "ALL");
    if (!cookiePath_.empty()) remove(cookiePath_.c_str());
}

// curl keeps the jar in memory and only writes it on cleanup; on a reader the
// process is usually killed (or the battery dies), so the session cookie would be
// lost. The cookie list is already in the Netscape format COOKIEFILE expects.
void Http::flushCookies() {
    if (!curl_ || cookiePath_.empty()) return;
    struct curl_slist *list = nullptr;
    if (curl_easy_getinfo(static_cast<CURL *>(curl_), CURLINFO_COOKIELIST, &list) != CURLE_OK) return;

    std::string data =
        "# Netscape HTTP Cookie File\n"
        "# author.today session, written by the PocketBook app. Delete to log out.\n\n";
    int count = 0;
    for (struct curl_slist *it = list; it; it = it->next) {
        data += it->data;
        data += '\n';
        count++;
    }
    if (list) curl_slist_free_all(list);
    if (count == 0 || !util::writeFile(cookiePath_, data)) return;
    chmod(cookiePath_.c_str(), 0600);  // the session cookie is a password equivalent
}

// Splits "https://host:port/path" into host and port.
void splitUrl(const std::string &url, std::string &host, std::string &port) {
    host.clear();
    port.clear();
    size_t schemeEnd = url.find("://");
    bool https = util::startsWith(url, "https");
    size_t hostStart = schemeEnd == std::string::npos ? 0 : schemeEnd + 3;
    size_t hostEnd = url.find('/', hostStart);
    std::string hostPort = url.substr(hostStart, hostEnd == std::string::npos
                                                     ? std::string::npos
                                                     : hostEnd - hostStart);
    size_t colon = hostPort.rfind(':');
    if (colon != std::string::npos) {
        host = hostPort.substr(0, colon);
        port = hostPort.substr(colon + 1);
    } else {
        host = hostPort;
        port = https ? "443" : "80";
    }
}

bool Http::applyCommon(const std::string &url) {
    CURL *c = static_cast<CURL *>(curl_);
    curl_easy_reset(c);
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 6L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, userAgent_.c_str());
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_TCP_KEEPALIVE, 1L);
    // Prefer IPv4: some PocketBook Wi-Fi stacks have no working IPv6 route and
    // curl would otherwise wait for the AAAA attempt to time out.
    curl_easy_setopt(c, CURLOPT_IPRESOLVE, (long)CURL_IPRESOLVE_V4);
    // Do not abort a live but slow transfer (e-ink Wi-Fi can be slow to start).
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 120L);

    // Resolve through the system resolver and pin the address for curl. If that
    // fails we stop here: curl's own c-ares would only wait for its timeout (the
    // firmware may have no /etc/resolv.conf), and the caller wants a quick answer
    // to retry a moment later.
    std::string host, port;
    splitUrl(url, host, port);
    if (resolve_) {
        curl_slist_free_all(static_cast<struct curl_slist *>(resolve_));
        resolve_ = nullptr;
    }
    dnsError_.clear();
    bool dnsOk = true;
    if (!host.empty()) {
        std::string ip = resolveIPv4(host);
        if (ip.empty()) {
            dnsError_ = host;
            dnsOk = false;
        } else {
            std::string entry = host + ":" + port + ":" + ip;
            struct curl_slist *list = curl_slist_append(nullptr, entry.c_str());
            curl_easy_setopt(c, CURLOPT_RESOLVE, list);
            resolve_ = list;
        }
    }

    if (!cookiePath_.empty()) {
        curl_easy_setopt(c, CURLOPT_COOKIEFILE, cookiePath_.c_str());
        curl_easy_setopt(c, CURLOPT_COOKIEJAR, cookiePath_.c_str());
    }
    // Certificates are always verified: there is no "ignore TLS errors" switch.
    if (useCaFile_ && !caFile_.empty()) {
        curl_easy_setopt(c, CURLOPT_CAINFO, caFile_.c_str());
    }
    return dnsOk;
}

HttpResult Http::get(const std::string &url, int timeoutSec) {
    HttpResult result;
    if (!curl_) {
        result.error = "curl init failed";
        return result;
    }
    CURL *c = static_cast<CURL *>(curl_);
    char errbuf[CURL_ERROR_SIZE];
    errbuf[0] = 0;
    if (!applyCommon(url)) {
        result.error = "не удалось разрешить " + dnsError_ + " (DNS)";
        return result;
    }
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errbuf);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, (long)timeoutSec);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &result.body);
    HeaderSink sink = {&result};
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, readHeader);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &sink);

    CURLcode rc = curl_easy_perform(c);
    if (shouldRetryWithCaFile((int)rc)) {
        // The certificate store of this firmware is unusable; try the bundle once.
        useCaFile_ = true;
        result.body.clear();
        curl_easy_setopt(c, CURLOPT_CAINFO, caFile_.c_str());
        rc = curl_easy_perform(c);
        if (rc != CURLE_OK) {
            useCaFile_ = false;
            caFileProvenBroken_ = true;
        }
    }
    curl_easy_getinfo(c, CURLINFO_NAMELOOKUP_TIME, &result.dnsTime);
    curl_easy_getinfo(c, CURLINFO_CONNECT_TIME, &result.connectTime);
    curl_easy_getinfo(c, CURLINFO_APPCONNECT_TIME, &result.tlsTime);
    rememberEffectiveUrl(c, result);
    if (rc != CURLE_OK) {
        result.error = errbuf[0] ? std::string(errbuf) : friendlyCurlError(rc);
        long status = 0;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
        result.status = status;
        return result;
    }
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &result.status);
    return result;
}

HttpResult Http::post(const std::string &url, const std::string &formBody, int timeoutSec) {
    HttpResult result;
    if (!curl_) {
        result.error = "curl init failed";
        return result;
    }
    CURL *c = static_cast<CURL *>(curl_);
    char errbuf[CURL_ERROR_SIZE];
    errbuf[0] = 0;
    if (!applyCommon(url)) {
        result.error = "не удалось разрешить " + dnsError_ + " (DNS)";
        return result;
    }
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errbuf);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, (long)timeoutSec);
    curl_easy_setopt(c, CURLOPT_POST, 1L);
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, formBody.c_str());
    curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)formBody.size());
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &result.body);
    HeaderSink sink = {&result};
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, readHeader);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &sink);
    // A browser-like form POST.
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, nullptr);
    curl_easy_setopt(c, CURLOPT_REFERER, url.c_str());

    CURLcode rc = curl_easy_perform(c);
    if (shouldRetryWithCaFile((int)rc)) {
        useCaFile_ = true;
        result.body.clear();
        curl_easy_setopt(c, CURLOPT_CAINFO, caFile_.c_str());
        rc = curl_easy_perform(c);
        if (rc != CURLE_OK) {
            useCaFile_ = false;
            caFileProvenBroken_ = true;
        }
    }
    curl_easy_getinfo(c, CURLINFO_NAMELOOKUP_TIME, &result.dnsTime);
    curl_easy_getinfo(c, CURLINFO_CONNECT_TIME, &result.connectTime);
    curl_easy_getinfo(c, CURLINFO_APPCONNECT_TIME, &result.tlsTime);
    rememberEffectiveUrl(c, result);
    if (rc != CURLE_OK) {
        result.error = errbuf[0] ? std::string(errbuf) : friendlyCurlError(rc);
        long status = 0;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
        result.status = status;
        return result;
    }
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &result.status);
    return result;
}

// JSON POST with extra headers: author.today fat-client endpoints
// (e.g. work/updateLibrary) expect Content-Type: application/json plus a
// RequestVerificationToken header taken from the page.
HttpResult Http::postJson(const std::string &url, const std::string &json,
                          const std::string &referer, const std::string &token,
                          int timeoutSec) {
    HttpResult result;
    if (!curl_) {
        result.error = "curl init failed";
        return result;
    }
    CURL *c = static_cast<CURL *>(curl_);
    char errbuf[CURL_ERROR_SIZE];
    errbuf[0] = 0;
    if (!applyCommon(url)) {
        result.error = "не удалось разрешить " + dnsError_ + " (DNS)";
        return result;
    }
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errbuf);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, (long)timeoutSec);
    curl_easy_setopt(c, CURLOPT_POST, 1L);
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, json.c_str());
    curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)json.size());
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &result.body);
    HeaderSink sink = {&result};
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, readHeader);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &sink);

    struct curl_slist *headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json; charset=utf-8");
    headers = curl_slist_append(headers, "X-Requested-With: XMLHttpRequest");
    headers = curl_slist_append(headers, "Accept: application/json, text/javascript, */*; q=0.01");
    std::string tokenHeader;
    if (!token.empty()) {
        tokenHeader = "RequestVerificationToken: " + token;
        headers = curl_slist_append(headers, tokenHeader.c_str());
    }
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    if (!referer.empty()) curl_easy_setopt(c, CURLOPT_REFERER, referer.c_str());

    CURLcode rc = curl_easy_perform(c);
    if (shouldRetryWithCaFile((int)rc)) {
        useCaFile_ = true;
        result.body.clear();
        curl_easy_setopt(c, CURLOPT_CAINFO, caFile_.c_str());
        rc = curl_easy_perform(c);
        if (rc != CURLE_OK) {
            useCaFile_ = false;
            caFileProvenBroken_ = true;
        }
    }
    curl_slist_free_all(headers);
    rememberEffectiveUrl(c, result);
    if (rc != CURLE_OK) {
        result.error = errbuf[0] ? std::string(errbuf) : friendlyCurlError(rc);
        long status = 0;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
        result.status = status;
        return result;
    }
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &result.status);
    return result;
}

HttpResult Http::download(const std::string &url, const std::string &destPath,
                          const ProgressFn &progress, int timeoutSec) {
    HttpResult result;
    if (!curl_) {
        result.error = "curl init failed";
        return result;
    }
    FILE *f = fopen(destPath.c_str(), "wb");
    if (!f) {
        result.error = "cannot write " + destPath;
        return result;
    }

    CURL *c = static_cast<CURL *>(curl_);
    char errbuf[CURL_ERROR_SIZE];
    errbuf[0] = 0;
    if (!applyCommon(url)) {
        result.error = "не удалось разрешить " + dnsError_ + " (DNS)";
        return result;
    }
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errbuf);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, (long)timeoutSec);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeToFile);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
    HeaderSink sink = {&result};
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, readHeader);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &sink);

    ProgressSink ps = {progress, 0};
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, onProgress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &ps);

    CURLcode rc = curl_easy_perform(c);
    if (shouldRetryWithCaFile((int)rc)) {
        useCaFile_ = true;
        fclose(f);
        f = fopen(destPath.c_str(), "wb");
        if (f) {
            curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
            curl_easy_setopt(c, CURLOPT_CAINFO, caFile_.c_str());
            rc = curl_easy_perform(c);
        }
        if (!f || rc != CURLE_OK) {
            useCaFile_ = false;
            caFileProvenBroken_ = true;
        }
    }
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &result.status);
    curl_off_t size = 0;
    curl_easy_getinfo(c, CURLINFO_SIZE_DOWNLOAD_T, &size);
    result.downloaded = (long long)size;
    rememberEffectiveUrl(c, result);
    if (f) fclose(f);

    if (rc != CURLE_OK) {
        result.error = errbuf[0] ? std::string(errbuf) : friendlyCurlError(rc);
        remove(destPath.c_str());
        return result;
    }
    if (result.status < 200 || result.status >= 300) {
        result.error = "HTTP " + std::to_string(result.status);
        remove(destPath.c_str());
        return result;
    }
    return result;
}
