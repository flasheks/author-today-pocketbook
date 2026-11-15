#include "util.h"

#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <sys/types.h>

namespace util {

std::string trim(const std::string &s) {
    size_t b = 0, e = s.size();
    while (b < e && (unsigned char)s[b] <= ' ') b++;
    while (e > b && (unsigned char)s[e - 1] <= ' ') e--;
    return s.substr(b, e - b);
}

bool startsWith(const std::string &s, const std::string &prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string &s, const std::string &suffix) {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool contains(const std::string &s, const std::string &needle) {
    return s.find(needle) != std::string::npos;
}

std::string pluralBooks(int count) {
    int n = count < 0 ? 0 : count;
    int mod100 = n % 100;
    int mod10 = n % 10;
    if (mod10 == 1 && mod100 != 11) return "книга";
    if (mod10 >= 2 && mod10 <= 4 && (mod100 < 12 || mod100 > 14)) return "книги";
    return "книг";
}

std::string toLowerAscii(std::string s) {
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (char)(s[i] - 'A' + 'a');
    }
    return s;
}

size_t findCI(const std::string &haystack, const std::string &needle, size_t from) {
    if (needle.empty()) return from <= haystack.size() ? from : std::string::npos;
    std::string hay = toLowerAscii(haystack);
    std::string ndl = toLowerAscii(needle);
    return hay.find(ndl, from);
}

// Decodes a named or numeric HTML entity body (without & and ;).
static std::string decodeEntity(const std::string &body) {
    if (body.empty()) return "";
    if (body[0] == '#') {
        long code = 0;
        bool hex = body.size() > 1 && (body[1] == 'x' || body[1] == 'X');
        size_t start = hex ? 2 : 1;
        for (size_t i = start; i < body.size(); i++) {
            char c = body[i];
            int v;
            if (c >= '0' && c <= '9') v = c - '0';
            else if (hex && c >= 'a' && c <= 'f') v = c - 'a' + 10;
            else if (hex && c >= 'A' && c <= 'F') v = c - 'A' + 10;
            else return "";
            code = code * (hex ? 16 : 10) + v;
            if (code > 0x10FFFF) return "";
        }
        std::string out;
        if (code < 0x80) {
            out += (char)code;
        } else if (code < 0x800) {
            out += (char)(0xC0 | (code >> 6));
            out += (char)(0x80 | (code & 0x3F));
        } else if (code < 0x10000) {
            out += (char)(0xE0 | (code >> 12));
            out += (char)(0x80 | ((code >> 6) & 0x3F));
            out += (char)(0x80 | (code & 0x3F));
        } else {
            out += (char)(0xF0 | (code >> 18));
            out += (char)(0x80 | ((code >> 12) & 0x3F));
            out += (char)(0x80 | ((code >> 6) & 0x3F));
            out += (char)(0x80 | (code & 0x3F));
        }
        return out;
    }
    if (body == "amp") return "&";
    if (body == "lt") return "<";
    if (body == "gt") return ">";
    if (body == "quot") return "\"";
    if (body == "apos") return "'";
    if (body == "nbsp") return " ";
    if (body == "mdash") return "\xE2\x80\x94";
    if (body == "ndash") return "\xE2\x80\x93";
    if (body == "laquo") return "\xC2\xAB";
    if (body == "raquo") return "\xC2\xBB";
    if (body == "hellip") return "\xE2\x80\xA6";
    if (body == "copy") return "\xC2\xA9";
    return "";
}

std::string htmlUnescape(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '&') { out += s[i]; continue; }
        size_t semi = s.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 12) { out += s[i]; continue; }
        std::string body = s.substr(i + 1, semi - i - 1);
        std::string dec = decodeEntity(body);
        if (dec.empty()) { out += s[i]; continue; }
        out += dec;
        i = semi;
    }
    return out;
}

std::string stripTags(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '<') { out += s[i]; continue; }
        size_t close = s.find('>', i + 1);
        if (close == std::string::npos) break;
        std::string tag = toLowerAscii(s.substr(i + 1, close - i - 1));
        // Keep words apart where markup clearly breaks them.
        if (startsWith(tag, "br") || startsWith(tag, "/p") || startsWith(tag, "/div") ||
            startsWith(tag, "/li") || startsWith(tag, "/h")) {
            out += ' ';
        }
        i = close;
    }
    return htmlUnescape(out);
}

std::string collapseSpaces(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    bool prevSpace = false;
    for (size_t i = 0; i < s.size(); i++) {
        bool space = (unsigned char)s[i] <= ' ';
        if (space) {
            if (!prevSpace) out += ' ';
        } else {
            out += s[i];
        }
        prevSpace = space;
    }
    return trim(out);
}

// Decodes one UTF-8 sequence at `i` (which points at its first byte) into a code
// point and advances `i`. Invalid input yields '?' and consumes one byte.
static unsigned decodeUtf8At(const std::string &s, size_t &i) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) {
        i++;
        return c;
    }
    int extra = 0;
    unsigned cp = 0;
    if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; }
    else { i++; return '?'; }
    if (i + extra >= s.size()) { i++; return '?'; }
    for (int k = 1; k <= extra; k++) {
        unsigned char cc = (unsigned char)s[i + k];
        if ((cc & 0xC0) != 0x80) { i++; return '?'; }
        cp = (cp << 6) | (cc & 0x3F);
    }
    i += extra + 1;
    return cp;
}

static void appendUtf8(std::string &out, unsigned cp) {
    if (cp < 0x80) {
        out += (char)cp;
    } else if (cp < 0x800) {
        out += (char)(0xC0 | (cp >> 6));
        out += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += (char)(0xE0 | (cp >> 12));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    } else {
        out += (char)(0xF0 | (cp >> 18));
        out += (char)(0x80 | ((cp >> 12) & 0x3F));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    }
}

// Reads one \uXXXX escape at s[i] (i points at the backslash) as 0..0xFFFF.
static bool readUnicodeEscape(const std::string &s, size_t &i, unsigned &unit) {
    if (i + 5 >= s.size() || s[i] != '\\' || s[i + 1] != 'u') return false;
    unsigned value = 0;
    for (size_t k = 2; k <= 5; k++) {
        char c = s[i + k];
        int v;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        else return false;
        value = value * 16 + (unsigned)v;
    }
    unit = value;
    i += 6;
    return true;
}

std::vector<unsigned> jsonStringUnits(const std::string &s, size_t quote, size_t *endQuote) {
    std::vector<unsigned> units;
    if (quote >= s.size()) {
        if (endQuote) *endQuote = s.size();
        return units;
    }
    char delim = s[quote];
    size_t i = quote + 1;
    while (i < s.size()) {
        char c = s[i];
        if (c == delim) {
            if (endQuote) *endQuote = i;
            return units;
        }
        if (c != '\\') {
            unsigned cp = decodeUtf8At(s, i);
            if (cp < 0x10000) {
                units.push_back(cp);
            } else {
                cp -= 0x10000;
                units.push_back(0xD800 + (cp >> 10));
                units.push_back(0xDC00 + (cp & 0x3FF));
            }
            continue;
        }
        if (i + 1 >= s.size()) break;
        char e = s[i + 1];
        unsigned unit = 0;
        switch (e) {
            case 'n': unit = '\n'; i += 2; break;
            case 't': unit = '\t'; i += 2; break;
            case 'r': unit = '\r'; i += 2; break;
            case 'b': unit = '\b'; i += 2; break;
            case 'f': unit = '\f'; i += 2; break;
            case '"': unit = '"'; i += 2; break;
            case '\'': unit = '\''; i += 2; break;
            case '\\': unit = '\\'; i += 2; break;
            case '/': unit = '/'; i += 2; break;
            case 'u':
                if (readUnicodeEscape(s, i, unit)) {
                    units.push_back(unit);
                    continue;
                }
                // Broken escape: keep the letter so nothing is lost.
                units.push_back('u');
                i += 2;
                continue;
            default:
                units.push_back((unsigned char)e);
                i += 2;
                continue;
        }
        units.push_back(unit);
    }
    if (endQuote) *endQuote = s.size();
    return units;
}

std::string utf16ToUtf8(const std::vector<unsigned> &units) {
    std::string out;
    out.reserve(units.size());
    for (size_t i = 0; i < units.size(); i++) {
        unsigned u = units[i];
        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < units.size() && units[i + 1] >= 0xDC00 &&
            units[i + 1] <= 0xDFFF) {
            unsigned cp = 0x10000 + ((u - 0xD800) << 10) + (units[i + 1] - 0xDC00);
            appendUtf8(out, cp);
            i++;
            continue;
        }
        appendUtf8(out, u);
    }
    return out;
}

std::string jsonString(const std::string &s, size_t quote, size_t *endQuote) {
    return utf16ToUtf8(jsonStringUnits(s, quote, endQuote));
}

// Minimal UTF-8 decoder used by slugify() to transliterate Cyrillic file names.
static unsigned decodeUtf8(const std::string &s, size_t &i) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { i++; return c; }
    int extra = 0;
    unsigned cp = 0;
    if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; }
    else { i++; return '?'; }
    if (i + extra >= s.size()) { i++; return '?'; }
    for (int k = 1; k <= extra; k++) {
        unsigned char cc = (unsigned char)s[i + k];
        if ((cc & 0xC0) != 0x80) { i++; return '?'; }
        cp = (cp << 6) | (cc & 0x3F);
    }
    i += extra + 1;
    return cp;
}

static const char *translit(unsigned cp) {
    switch (cp) {
        case 0x410: return "a";  case 0x411: return "b";  case 0x412: return "v";
        case 0x413: return "g";  case 0x414: return "d";  case 0x415: return "e";
        case 0x416: return "zh"; case 0x417: return "z";  case 0x418: return "i";
        case 0x419: return "j";  case 0x41A: return "k";  case 0x41B: return "l";
        case 0x41C: return "m";  case 0x41D: return "n";  case 0x41E: return "o";
        case 0x41F: return "p";  case 0x420: return "r";  case 0x421: return "s";
        case 0x422: return "t";  case 0x423: return "u";  case 0x424: return "f";
        case 0x425: return "h";  case 0x426: return "c";  case 0x427: return "ch";
        case 0x428: return "sh"; case 0x429: return "sch";case 0x42A: return "";
        case 0x42B: return "y";  case 0x42C: return "";   case 0x42D: return "e";
        case 0x42E: return "yu"; case 0x42F: return "ya";
        case 0x401: return "e";  case 0x451: return "e";
        case 0x430: return "a";  case 0x431: return "b";  case 0x432: return "v";
        case 0x433: return "g";  case 0x434: return "d";  case 0x435: return "e";
        case 0x436: return "zh"; case 0x437: return "z";  case 0x438: return "i";
        case 0x439: return "j";  case 0x43A: return "k";  case 0x43B: return "l";
        case 0x43C: return "m";  case 0x43D: return "n";  case 0x43E: return "o";
        case 0x43F: return "p";  case 0x440: return "r";  case 0x441: return "s";
        case 0x442: return "t";  case 0x443: return "u";  case 0x444: return "f";
        case 0x445: return "h";  case 0x446: return "c";  case 0x447: return "ch";
        case 0x448: return "sh"; case 0x449: return "sch";case 0x44A: return "";
        case 0x44B: return "y";  case 0x44C: return "";   case 0x44D: return "e";
        case 0x44E: return "yu"; case 0x44F: return "ya";
        case 0x2116: return "no";
        default: return nullptr;
    }
}

std::string slugify(const std::string &s, size_t maxLen) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        unsigned cp = decodeUtf8(s, i);
        if (cp < 0x80) {
            char c = (char)cp;
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
            else if (c >= 'A' && c <= 'Z') out += (char)(c - 'A' + 'a');
            else if (c == ' ' || c == '_' || c == '-' || c == '.') out += '-';
            continue;
        }
        const char *t = translit(cp);
        if (t) out += t;
    }
    std::string cleaned;
    bool prevDash = false;
    for (size_t i = 0; i < out.size(); i++) {
        if (out[i] == '-') {
            if (!prevDash && !cleaned.empty()) cleaned += '-';
            prevDash = true;
        } else {
            cleaned += out[i];
            prevDash = false;
        }
    }
    while (!cleaned.empty() && cleaned[cleaned.size() - 1] == '-') cleaned.erase(cleaned.size() - 1);
    if (cleaned.size() > maxLen) {
        cleaned = cleaned.substr(0, maxLen);
        while (!cleaned.empty() && cleaned[cleaned.size() - 1] == '-') cleaned.erase(cleaned.size() - 1);
    }
    return cleaned;
}

std::string urlEncode(const std::string &s) {
    static const char *hex = "0123456789ABCDEF";
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out += (char)c;
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0x0F];
        }
    }
    return out;
}

std::string urlDecode(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) {
            auto hexVal = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            int hi = hexVal(s[i + 1]), lo = hexVal(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out += (char)(hi * 16 + lo);
                i += 2;
                continue;
            }
        }
        out += s[i];
    }
    return out;
}

bool readFile(const std::string &path, std::string &out) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    out.clear();
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

bool writeFile(const std::string &path, const std::string &data) {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return false;
    size_t written = data.empty() ? 0 : fwrite(data.data(), 1, data.size(), f);
    fclose(f);
    return written == data.size();
}

bool fileExists(const std::string &path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

bool makeDirs(const std::string &path) {
    if (path.empty()) return false;
    std::string cur;
    for (size_t i = 0; i <= path.size(); i++) {
        if (i == path.size() || path[i] == '/') {
            if (!cur.empty() && cur != "/") mkdir(cur.c_str(), 0777);
            if (i == path.size()) break;
        }
        cur += path[i];
    }
    return fileExists(path);
}

std::vector<std::string> splitLines(const std::string &s) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= s.size()) {
        size_t nl = s.find('\n', start);
        if (nl == std::string::npos) {
            if (start < s.size()) lines.push_back(s.substr(start));
            break;
        }
        std::string line = s.substr(start, nl - start);
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        lines.push_back(line);
        start = nl + 1;
    }
    return lines;
}

std::string formatBytes(long long bytes) {
    char buf[64];
    if (bytes < 1024) snprintf(buf, sizeof(buf), "%lld B", bytes);
    else if (bytes < 1024 * 1024) snprintf(buf, sizeof(buf), "%.0f KB", bytes / 1024.0);
    else snprintf(buf, sizeof(buf), "%.1f MB", bytes / (1024.0 * 1024.0));
    return buf;
}

std::string basenameOf(const std::string &path) {
    size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

} // namespace util
