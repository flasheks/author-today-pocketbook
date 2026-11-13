#include "http.h"

#include <curl/curl.h>

#include <cstdio>
#include <cstring>
#include <ctime>

#include "util.h"

namespace {

const char *kUserAgentDefault =
    "Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
    "AuthorTodayPB/1.0";

const char *kCaCandidates[] = {
    "/etc/ssl/certs/ca-certificates.crt",
    "/mnt/secure/ssl/certs/ca-certificates.crt",
    "/etc/ssl/cert.pem",
    "/usr/share/ca-certificates/ca-certificates.crt",
    "/mnt/ext1/system/ssl/ca-certificates.crt",
};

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

// Turns libcurl codes into something a reader user can act on.
std::string friendlyCurlError(CURLcode rc) {
    if (rc == CURLE_COULDNT_RESOLVE_HOST) return "нет сети или DNS — проверьте Wi-Fi";
    if (rc == CURLE_COULDNT_CONNECT) return "не удалось подключиться — проверьте Wi-Fi";
    if (rc == CURLE_OPERATION_TIMEDOUT) return "таймаут сети";
    if (rc == CURLE_SSL_CONNECT_ERROR) return "TLS: ошибка соединения";
    if (rc == CURLE_PEER_FAILED_VERIFICATION) return "TLS: сертификат не проверен (нет CA)";
    if (rc == CURLE_SEND_ERROR || rc == CURLE_RECV_ERROR) return "соединение оборвалось";
    return curl_easy_strerror(rc);
}

} // namespace

Http::Http() {
    initCurlOnce();
    curl_ = curl_easy_init();
    userAgent_ = kUserAgentDefault;
    for (size_t i = 0; i < sizeof(kCaCandidates) / sizeof(kCaCandidates[0]); i++) {
        if (util::fileExists(kCaCandidates[i])) {
            caBundle_ = kCaCandidates[i];
            break;
        }
    }
}

Http::~Http() {
    if (curl_) curl_easy_cleanup(static_cast<CURL *>(curl_));
}

void Http::configure(const std::string &cookiePath, const std::string &userAgent) {
    cookiePath_ = cookiePath;
    if (!userAgent.empty()) userAgent_ = userAgent;
}

void Http::clearCookies() {
    if (curl_) curl_easy_setopt(static_cast<CURL *>(curl_), CURLOPT_COOKIELIST, "ALL");
    if (!cookiePath_.empty()) remove(cookiePath_.c_str());
}

void Http::applyCommon(const std::string &url) {
    CURL *c = static_cast<CURL *>(curl_);
    curl_easy_reset(c);
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 6L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, userAgent_.c_str());
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_TCP_KEEPALIVE, 1L);
    // Do not hang forever on a stalled transfer.
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 40L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 60L);
    if (!cookiePath_.empty()) {
        curl_easy_setopt(c, CURLOPT_COOKIEFILE, cookiePath_.c_str());
        curl_easy_setopt(c, CURLOPT_COOKIEJAR, cookiePath_.c_str());
    }
    if (insecure_) {
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    } else if (!caBundle_.empty()) {
        curl_easy_setopt(c, CURLOPT_CAINFO, caBundle_.c_str());
    }
}

HttpResult Http::get(const std::string &url, int timeoutSec) {
    HttpResult result;
    if (!curl_) {
        result.error = "curl init failed";
        return result;
    }
    CURL *c = static_cast<CURL *>(curl_);
    applyCommon(url);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, (long)timeoutSec);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &result.body);
    HeaderSink sink = {&result};
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, readHeader);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &sink);

    CURLcode rc = curl_easy_perform(c);
    if (rc != CURLE_OK) {
        result.error = friendlyCurlError(rc);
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
    applyCommon(url);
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
    if (rc != CURLE_OK) {
        result.error = friendlyCurlError(rc);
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
    applyCommon(url);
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
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &result.status);
    curl_off_t size = 0;
    curl_easy_getinfo(c, CURLINFO_SIZE_DOWNLOAD_T, &size);
    result.downloaded = (long long)size;
    fclose(f);

    if (rc != CURLE_OK) {
        result.error = friendlyCurlError(rc);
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
