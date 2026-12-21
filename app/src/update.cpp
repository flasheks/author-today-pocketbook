#include "update.h"

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/sha.h>

#include <cstdio>
#include <cstring>

namespace update {
namespace {

// Minimal JSON string/number extraction for the flat manifest object.
std::string jsonString(const std::string &json, const std::string &key) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return "";
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return "";
    pos++;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\n' ||
                                 json[pos] == '\r')) {
        pos++;
    }
    if (pos >= json.size() || json[pos] != '"') return "";
    pos++;
    std::string out;
    while (pos < json.size() && json[pos] != '"') {
        char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            char e = json[pos++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'u': {
                    // \uXXXX: keep the BMP code point as UTF-8 (notes only need this).
                    if (pos + 4 <= json.size()) {
                        unsigned code = 0;
                        bool ok = true;
                        for (int i = 0; i < 4; i++) {
                            char h = json[pos + i];
                            code <<= 4;
                            if (h >= '0' && h <= '9') code |= (unsigned)(h - '0');
                            else if (h >= 'a' && h <= 'f') code |= (unsigned)(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') code |= (unsigned)(h - 'A' + 10);
                            else { ok = false; break; }
                        }
                        if (ok) {
                            pos += 4;
                            if (code < 0x80) {
                                out += (char)code;
                            } else if (code < 0x800) {
                                out += (char)(0xC0 | (code >> 6));
                                out += (char)(0x80 | (code & 0x3F));
                            } else {
                                out += (char)(0xE0 | (code >> 12));
                                out += (char)(0x80 | ((code >> 6) & 0x3F));
                                out += (char)(0x80 | (code & 0x3F));
                            }
                        }
                    }
                    break;
                }
                default: out += e; break;
            }
        } else {
            out += c;
        }
    }
    return out;
}

long long jsonNumber(const std::string &json, const std::string &key) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return 0;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return 0;
    pos++;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\n' ||
                                 json[pos] == '\r')) {
        pos++;
    }
    return atoll(json.c_str() + pos);
}

}  // namespace

const char *manifestUrl() {
#ifdef AT_UPDATE_MANIFEST_URL
    return AT_UPDATE_MANIFEST_URL;  // test builds point at the fake site
#else
    return "https://github.com/flasheks/author-today-pocketbook/"
           "releases/latest/download/latest.json";
#endif
}

bool parseManifest(const std::string &json, UpdateInfo &info, std::string &err) {
    info = UpdateInfo();
    info.version = jsonString(json, "version");
    info.url = jsonString(json, "url");
    info.sigUrl = jsonString(json, "sig");
    info.sha256 = jsonString(json, "sha256");
    info.size = jsonNumber(json, "size");
    info.notes = jsonString(json, "notes");

    if (info.version.empty()) {
        err = "в манифесте нет версии";
        return false;
    }
    if (info.url.empty()) {
        err = "в манифесте нет ссылки на файл";
        return false;
    }
    if (info.sha256.empty()) {
        err = "в манифесте нет контрольной суммы";
        return false;
    }
    if (info.sigUrl.empty()) info.sigUrl = info.url + ".sig";
    // Normalise the hex to lowercase for the comparison later.
    for (size_t i = 0; i < info.sha256.size(); i++) {
        if (info.sha256[i] >= 'A' && info.sha256[i] <= 'F') {
            info.sha256[i] = (char)(info.sha256[i] - 'A' + 'a');
        }
    }
    return true;
}

namespace {
// Compares the text between a number and the next dot: "" is a final release and wins
// over any prerelease suffix; otherwise plain string order ("b1" < "b2").
int compareSuffix(const std::string &a, const std::string &b) {
    if (a == b) return 0;
    if (a.empty()) return 1;
    if (b.empty()) return -1;
    return a < b ? -1 : 1;
}
}  // namespace

bool versionNewer(const std::string &remote, const std::string &current) {
    size_t r = 0;
    size_t c = 0;
    while (r < remote.size() || c < current.size()) {
        long rv = 0;
        long cv = 0;
        while (r < remote.size() && remote[r] >= '0' && remote[r] <= '9') {
            rv = rv * 10 + (remote[r] - '0');
            r++;
        }
        while (c < current.size() && current[c] >= '0' && current[c] <= '9') {
            cv = cv * 10 + (current[c] - '0');
            c++;
        }
        if (rv != cv) return rv > cv;
        // Suffixes like "_b1" belong to this number, up to the next dot.
        size_t rs = r;
        while (r < remote.size() && remote[r] != '.') r++;
        std::string rSuffix = remote.substr(rs, r - rs);
        size_t cs = c;
        while (c < current.size() && current[c] != '.') c++;
        std::string cSuffix = current.substr(cs, c - cs);
        int cmp = compareSuffix(rSuffix, cSuffix);
        if (cmp != 0) return cmp > 0;
        if (r < remote.size()) r++;
        if (c < current.size()) c++;
    }
    return false;
}

std::string resolveUrl(const std::string &base, const std::string &ref) {
    if (ref.empty()) return "";
    if (ref.find("://") != std::string::npos) return ref;
    if (ref[0] == '/') {
        // Same scheme and host, absolute path.
        size_t scheme = base.find("://");
        if (scheme == std::string::npos) return ref;
        size_t hostEnd = base.find('/', scheme + 3);
        if (hostEnd == std::string::npos) return base + ref;
        return base.substr(0, hostEnd) + ref;
    }
    size_t slash = base.rfind('/');
    if (slash == std::string::npos) return ref;
    return base.substr(0, slash + 1) + ref;
}

std::string sha256Hex(const std::string &data) {
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256((const unsigned char *)data.data(), data.size(), digest);
    char hex[SHA256_DIGEST_LENGTH * 2 + 1];
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++) {
        snprintf(hex + i * 2, 3, "%02x", digest[i]);
    }
    hex[SHA256_DIGEST_LENGTH * 2] = '\0';
    return hex;
}

bool verifySignature(const std::string &data, const std::string &signature,
                     const std::string &publicKeyPem) {
    if (signature.empty() || publicKeyPem.empty()) return false;
    BIO *bio = BIO_new_mem_buf(publicKeyPem.data(), (int)publicKeyPem.size());
    if (!bio) return false;
    EVP_PKEY *key = PEM_read_bio_PUBKEY(bio, nullptr, nullptr, nullptr);
    BIO_free(bio);
    if (!key) return false;

    EVP_MD_CTX *ctx = EVP_MD_CTX_create();
    bool ok = false;
    if (ctx && EVP_VerifyInit_ex(ctx, EVP_sha256(), nullptr) == 1 &&
        EVP_VerifyUpdate(ctx, data.data(), data.size()) == 1 &&
        EVP_VerifyFinal(ctx, (const unsigned char *)signature.data(),
                        (unsigned int)signature.size(), key) == 1) {
        ok = true;
    }
    if (ctx) EVP_MD_CTX_destroy(ctx);
    EVP_PKEY_free(key);
    return ok;
}

bool looksLikeArmApp(const std::string &data) {
    if (data.size() < 64 || data.size() > 32 * 1024 * 1024) return false;
    static const unsigned char kElf[4] = {0x7F, 'E', 'L', 'F'};
    if (memcmp(data.data(), kElf, 4) != 0) return false;
    // e_machine at offset 18 (little-endian): 40 = ARM.
    unsigned char lo = (unsigned char)data[18];
    unsigned char hi = (unsigned char)data[19];
    unsigned machine = (unsigned)lo | ((unsigned)hi << 8);
    return machine == 40;
}

}  // namespace update
