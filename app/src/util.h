// Small string/file helpers shared by the whole app.
#pragma once

#include <string>
#include <vector>

namespace util {

std::string trim(const std::string &s);
bool startsWith(const std::string &s, const std::string &prefix);
bool endsWith(const std::string &s, const std::string &suffix);
bool contains(const std::string &s, const std::string &needle);
size_t findCI(const std::string &haystack, const std::string &needle, size_t from = 0);
std::string toLowerAscii(std::string s);

// Russian plural of "книга": 1 книга, 2 книги, 5 книг (also 11 книг, 21 книга).
std::string pluralBooks(int count);

// HTML helpers (author.today serves HTML, we only need a few attributes/texts).
std::string htmlUnescape(const std::string &s);
std::string stripTags(const std::string &s);
std::string collapseSpaces(const std::string &s);

// JSON / JS string literals. `quote` is the index of the opening quote; the
// content is decoded to UTF-8 and `endQuote` (optional) receives the index of the
// closing quote. jsonStringUnits keeps UTF-16 code units instead: author.today
// obfuscates chapter text per UTF-16 unit (charCodeAt in the site's JS), so
// decoding has to work on units, not on UTF-8 bytes.
std::string jsonString(const std::string &s, size_t quote, size_t *endQuote = nullptr);
std::vector<unsigned> jsonStringUnits(const std::string &s, size_t quote,
                                      size_t *endQuote = nullptr);
std::string utf16ToUtf8(const std::vector<unsigned> &units);

// Filesystem / encoding helpers.
std::string slugify(const std::string &s, size_t maxLen = 80);
std::string urlEncode(const std::string &s);
std::string urlDecode(const std::string &s);

bool readFile(const std::string &path, std::string &out);
bool writeFile(const std::string &path, const std::string &data);
bool fileExists(const std::string &path);
bool makeDirs(const std::string &path);
std::vector<std::string> splitLines(const std::string &s);

std::string formatBytes(long long bytes);
std::string basenameOf(const std::string &path);

} // namespace util
