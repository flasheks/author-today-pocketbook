// TLS probe built exactly like the portable app (static curl/cares/zlib,
// bundled OpenSSL): which CA source works?
#include <curl/curl.h>

#include <cstdio>

static size_t sink(char *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t *total = (size_t *)userdata;
    *total += size * nmemb;
    return size * nmemb;
}

int main() {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    const char *cas[] = {
        nullptr,
        "/etc/ssl/certs/ca-certificates.crt",
        "/tmp/ca-test.crt",
        "/mnt/ext1/system/lib/author.today/ca-bundle.crt",
        "/mnt/secure/ca-certificates.crt",
    };
    for (size_t i = 0; i < sizeof(cas) / sizeof(cas[0]); i++) {
        CURL *curl = curl_easy_init();
        size_t bytes = 0;
        char errbuf[CURL_ERROR_SIZE];
        errbuf[0] = 0;
        curl_easy_setopt(curl, CURLOPT_URL, "https://author.today/");
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 25L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, sink);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &bytes);
        curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errbuf);
        if (cas[i]) curl_easy_setopt(curl, CURLOPT_CAINFO, cas[i]);
        CURLcode rc = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        printf("ca=%-55s rc=%d status=%ld bytes=%d err=%s\n", cas[i] ? cas[i] : "(built-in)",
               (int)rc, status, (int)bytes, errbuf[0] ? errbuf : curl_easy_strerror(rc));
        curl_easy_cleanup(curl);
    }
    curl_global_cleanup();
    return 0;
}
