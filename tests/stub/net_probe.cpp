// Minimal ARM/libcurl probe: shows why HTTPS fails inside qemu-user.
// Build & run via scripts/net_probe.sh
#include <curl/curl.h>

#include <cstdio>
#include <cstring>

static size_t sink(char *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t *total = (size_t *)userdata;
    *total += size * nmemb;
    return size * nmemb;
}

int main() {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    const char *caPaths[] = {nullptr, "/etc/ssl/certs/ca-certificates.crt",
                             "/tmp/ca-test.crt"};
    const char *urls[] = {"https://author.today/", "http://author.today/"};

    for (size_t u = 0; u < 2; u++) {
        for (size_t c = 0; c < 3; c++) {
            CURL *curl = curl_easy_init();
            size_t bytes = 0;
            char errbuf[CURL_ERROR_SIZE];
            errbuf[0] = 0;
            curl_easy_setopt(curl, CURLOPT_URL, urls[u]);
            curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, sink);
            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &bytes);
            curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errbuf);
            if (caPaths[c]) curl_easy_setopt(curl, CURLOPT_CAINFO, caPaths[c]);
            CURLcode rc = curl_easy_perform(curl);
            long status = 0;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
            printf("url=%s ca=%s rc=%d (%s) status=%ld bytes=%d errbuf=%s\n", urls[u],
                   caPaths[c] ? caPaths[c] : "(default)", (int)rc, curl_easy_strerror(rc), status,
                   (int)bytes, errbuf);
            curl_easy_cleanup(curl);
        }
    }
    curl_global_cleanup();
    return 0;
}
