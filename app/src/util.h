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

// HTML helpers (author.today serves HTML, we only need a few attributes/texts).
std::string htmlUnescape(const std::string &s);
std::string stripTags(const std::string &s);
std::string collapseSpaces(const std::string &s);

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
