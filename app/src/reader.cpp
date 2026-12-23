#include "reader.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "util.h"

namespace {

// The page contains the key in more than one place (an HTML template with
// &quot;…&quot; and the real JS object), so the first occurrence followed by a
// string literal wins.
std::string stringAfterKey(const std::string &s, const std::string &key, size_t from = 0) {
    size_t p = from;
    while ((p = s.find(key, p)) != std::string::npos) {
        size_t q = p + key.size();
        while (q < s.size() && (s[q] == ' ' || s[q] == '\t')) q++;
        if (q < s.size() && (s[q] == '"' || s[q] == '\'')) return util::jsonString(s, q);
        p += key.size();
    }
    return "";
}

bool numberAfterKey(const std::string &s, const std::string &key, long &value, size_t from = 0) {
    size_t p = from;
    while ((p = s.find(key, p)) != std::string::npos) {
        size_t q = p + key.size();
        while (q < s.size() && (s[q] == ' ' || s[q] == '\t' || s[q] == '"' || s[q] == '\'')) q++;
        size_t start = q;
        long v = 0;
        while (q < s.size() && s[q] >= '0' && s[q] <= '9') {
            v = v * 10 + (s[q] - '0');
            q++;
        }
        if (q > start) {
            value = v;
            return true;
        }
        p += key.size();
    }
    return false;
}

bool doubleAfterKey(const std::string &s, const std::string &key, double &value, size_t from = 0) {
    size_t p = from;
    while ((p = s.find(key, p)) != std::string::npos) {
        size_t q = p + key.size();
        while (q < s.size() && (s[q] == ' ' || s[q] == '\t')) q++;
        size_t start = q;
        while (q < s.size() && ((s[q] >= '0' && s[q] <= '9') || s[q] == '.' || s[q] == ',' ||
                                s[q] == '-' || s[q] == '+' || s[q] == 'e' || s[q] == 'E')) {
            q++;
        }
        if (q > start) {
            value = atof(s.substr(start, q - start).c_str());
            return true;
        }
        p += key.size();
    }
    return false;
}

// Finds the bracket closing the one at `open`, skipping over strings.
size_t matchBracket(const std::string &s, size_t open, char openChar, char closeChar) {
    int depth = 0;
    char quote = 0;
    for (size_t i = open; i < s.size(); i++) {
        char c = s[i];
        if (quote) {
            if (c == '\\') {
                i++;
            } else if (c == quote) {
                quote = 0;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == openChar) {
            depth++;
        } else if (c == closeChar) {
            depth--;
            if (depth == 0) return i;
        }
    }
    return std::string::npos;
}

bool parseChapterObject(const std::string &obj, ReaderChapter &chapter) {
    long id = 0;
    if (!numberAfterKey(obj, "\"id\":", id)) return false;
    chapter.id = std::to_string(id);
    chapter.title = stringAfterKey(obj, "\"title\":");
    long length = 0;
    if (numberAfterKey(obj, "\"textLength\":", length)) chapter.textLength = (int)length;
    return true;
}

bool isBlockTag(const std::string &tag) {
    static const char *blocks[] = {"p",    "div",  "h1",   "h2",   "h3",  "h4",   "h5",  "h6",
                                   "li",   "tr",   "table", "section", "blockquote", "figure",
                                   "figcaption", "hr", "header", "footer", "article"};
    std::string bare = tag;
    if (!bare.empty() && bare[0] == '/') bare.erase(0, 1);
    for (size_t i = 0; i < sizeof(blocks) / sizeof(blocks[0]); i++) {
        if (bare == blocks[i]) return true;
    }
    return false;
}

} // namespace

size_t ReaderBook::startIndex() const {
    for (size_t i = 0; i < chapters.size(); i++) {
        if (chapters[i].id == startChapterId) return i;
    }
    return 0;
}

namespace reader {

bool parseBookPage(const std::string &html, ReaderBook &book) {
    book = ReaderBook();

    long userId = 0;
    if (numberAfterKey(html, "userId:", userId)) book.userId = std::to_string(userId);
    book.title = stringAfterKey(html, "workTitle:");
    book.author = stringAfterKey(html, "authorName:");
    book.sessionId = stringAfterKey(html, "sessionId:");
    long startChapter = 0;
    if (numberAfterKey(html, "chapterId:", startChapter)) {
        book.startChapterId = std::to_string(startChapter);
    }
    double progress = 0;
    if (doubleAfterKey(html, "chapterProgress:", progress)) book.startProgress = progress;

    size_t key = html.find("chapters:");
    if (key == std::string::npos) return false;
    size_t open = html.find('[', key);
    if (open == std::string::npos) return false;
    size_t close = matchBracket(html, open, '[', ']');
    if (close == std::string::npos) return false;

    size_t pos = open + 1;
    while (pos < close) {
        size_t objStart = html.find('{', pos);
        if (objStart == std::string::npos || objStart >= close) break;
        size_t objEnd = matchBracket(html, objStart, '{', '}');
        if (objEnd == std::string::npos || objEnd > close) break;
        ReaderChapter chapter;
        if (parseChapterObject(html.substr(objStart, objEnd - objStart + 1), chapter)) {
            book.chapters.push_back(chapter);
        }
        pos = objEnd + 1;
    }
    return !book.chapters.empty();
}

std::string decodeChapter(const std::string &json, const std::string &secret,
                          const std::string &userId) {
    size_t key = json.find("\"text\":");
    if (key == std::string::npos) return "";
    size_t q = json.find('"', key + 7);
    if (q == std::string::npos) return "";

    std::vector<unsigned> units = util::jsonStringUnits(json, q);
    if (units.empty()) return "";

    std::string key_ = std::string(secret.rbegin(), secret.rend()) + "@_@" + userId;
    for (size_t i = 0; i < units.size(); i++) {
        units[i] = units[i] ^ (unsigned char)key_[i % key_.size()];
    }
    return util::utf16ToUtf8(units);
}

std::string firstMessage(const std::string &json) {
    size_t p = json.find("\"messages\"");
    if (p == std::string::npos) return "";
    size_t bracket = json.find('[', p);
    if (bracket == std::string::npos) return "";
    size_t q = json.find('"', bracket);
    if (q == std::string::npos) return "";
    return util::jsonString(json, q);
}

std::string htmlToText(const std::string &html) {
    std::string raw;
    raw.reserve(html.size());
    size_t i = 0;
    while (i < html.size()) {
        char c = html[i];
        if (c != '<') {
            raw += c;
            i++;
            continue;
        }
        size_t end = html.find('>', i);
        if (end == std::string::npos) break;
        std::string tag = util::toLowerAscii(html.substr(i + 1, std::min<size_t>(end - i - 1, 32)));
        size_t cut = tag.find_first_of(" \t\r\n/");
        if (cut != std::string::npos) tag.erase(cut);

        if (tag == "br") {
            // A line break inside a paragraph: the text is re-flowed anyway, so it
            // is just a word boundary.
            raw += ' ';
        } else if (tag == "script" || tag == "style") {
            std::string closing = "</" + tag;
            size_t closeTag = util::findCI(html, closing, end);
            if (closeTag == std::string::npos) break;
            size_t closeEnd = html.find('>', closeTag);
            i = closeEnd == std::string::npos ? html.size() : closeEnd + 1;
            continue;
        } else if (isBlockTag(tag)) {
            raw += "\n\n";
        }
        i = end + 1;
    }

    // Paragraphs: drop markup-free empty lines, collapse the rest.
    std::vector<std::string> lines = util::splitLines(raw);
    std::string text;
    for (size_t k = 0; k < lines.size(); k++) {
        std::string line = util::collapseSpaces(util::htmlUnescape(lines[k]));
        if (line.empty()) continue;
        if (!text.empty()) text += "\n\n";
        text += line;
    }
    return text;
}

// Lines are re-flowed for the screen, so paragraphs are not separated by blank
// lines: the first line of every paragraph gets an indent instead (see TextLine).
std::vector<TextLine> wrapText(const std::string &text, int maxWidth, int indentWidth,
                               const MeasureFn &measure) {
    std::vector<TextLine> lines;
    if (maxWidth <= 0 || !measure) return lines;
    if (indentWidth < 0 || indentWidth > maxWidth / 2) indentWidth = maxWidth / 2;

    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        size_t end = nl == std::string::npos ? text.size() : nl;
        std::string paragraph = util::collapseSpaces(text.substr(pos, end - pos));
        pos = nl == std::string::npos ? text.size() + 1 : nl + 1;
        if (paragraph.empty()) continue;

        bool firstLine = true;
        std::string line;
        auto flush = [&]() {
            if (line.empty()) return;
            TextLine out;
            out.text = line;
            out.paragraphStart = firstLine;
            lines.push_back(out);
            line.clear();
            firstLine = false;
        };

        size_t start = 0;
        while (start < paragraph.size()) {
            size_t space = paragraph.find(' ', start);
            std::string word =
                paragraph.substr(start, space == std::string::npos ? std::string::npos : space - start);
            start = space == std::string::npos ? paragraph.size() : space + 1;
            if (word.empty()) continue;

            int limit = firstLine ? maxWidth - indentWidth : maxWidth;
            std::string candidate = line.empty() ? word : line + " " + word;
            if (measure(candidate) <= limit) {
                line = candidate;
                continue;
            }
            if (!line.empty()) flush();

            limit = firstLine ? maxWidth - indentWidth : maxWidth;
            if (measure(word) <= limit) {
                line = word;
                continue;
            }

            // A single word wider than the column: break it by characters.
            std::string part;
            size_t k = 0;
            while (k < word.size()) {
                size_t step = 1;
                unsigned char c = (unsigned char)word[k];
                if ((c & 0xE0) == 0xC0) step = 2;
                else if ((c & 0xF0) == 0xE0) step = 3;
                else if ((c & 0xF8) == 0xF0) step = 4;
                if (k + step > word.size()) step = word.size() - k;
                std::string next = part + word.substr(k, step);
                int partLimit = firstLine ? maxWidth - indentWidth : maxWidth;
                if (!part.empty() && measure(next) > partLimit) {
                    TextLine out;
                    out.text = part;
                    out.paragraphStart = firstLine;
                    lines.push_back(out);
                    firstLine = false;
                    part = word.substr(k, step);
                } else {
                    part = next;
                }
                k += step;
            }
            line = part;
        }
        flush();
    }
    return lines;
}

namespace {
// Number of UTF-8 code points (characters), not bytes: the site counts characters, and
// spaces (1 byte) vs Cyrillic letters (2 bytes) would otherwise skew the percent.
size_t utf8Length(const std::string &s) {
    size_t n = 0;
    for (size_t i = 0; i < s.size(); i++) {
        if (((unsigned char)s[i] & 0xC0) != 0x80) n++;  // not a continuation byte
    }
    return n;
}

// Character offsets before every wrapped line.
std::vector<size_t> lineCharOffsets(const std::vector<TextLine> &lines) {
    std::vector<size_t> offsets(lines.size() + 1, 0);
    for (size_t i = 0; i < lines.size(); i++) {
        offsets[i + 1] = offsets[i] + utf8Length(lines[i].text);
    }
    return offsets;
}
}  // namespace

double chapterPercentAtLine(const std::vector<TextLine> &lines, size_t line) {
    if (lines.empty()) return 0;
    std::vector<size_t> offsets = lineCharOffsets(lines);
    if (line > lines.size()) line = lines.size();
    size_t total = offsets[lines.size()];
    if (total == 0) return 0;
    double percent = (double)offsets[line] / (double)total * 100.0;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    return percent;
}

size_t pageFromChapterPercent(const std::vector<TextLine> &lines, const std::vector<size_t> &pages,
                              double percent) {
    if (pages.empty()) return 0;
    if (pages.size() <= 1) return 0;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    std::vector<size_t> offsets = lineCharOffsets(lines);
    size_t total = offsets[lines.size()];
    if (total == 0) return 0;
    size_t target = (size_t)(percent / 100.0 * (double)total + 0.5);
    size_t best = 0;
    for (size_t p = 0; p < pages.size(); p++) {
        size_t start = pages[p];
        if (start > lines.size()) start = lines.size();
        if (offsets[start] <= target) {
            best = p;
        } else {
            break;
        }
    }
    return best;
}

size_t mapChapter(const std::vector<ReaderChapter> &local, size_t localIndex,
                  const std::vector<ReaderChapter> &site) {
    if (site.empty()) return 0;
    if (localIndex >= local.size()) return site.size() - 1;

    // The FB2 titles usually repeat the site's chapter titles.
    const std::string &title = local[localIndex].title;
    if (!title.empty()) {
        for (size_t i = 0; i < site.size(); i++) {
            if (site[i].title == title) return i;
        }
    }
    if (local.size() <= 1) return 0;
    double share = (double)localIndex / (double)(local.size() - 1);
    size_t index = (size_t)(share * (double)(site.size() - 1) + 0.5);
    if (index >= site.size()) index = site.size() - 1;
    return index;
}

std::vector<size_t> paginate(const std::vector<TextLine> &lines, int linesPerPage) {
    std::vector<size_t> pages;
    if (linesPerPage < 1) linesPerPage = 1;
    for (size_t i = 0; i < lines.size(); i += (size_t)linesPerPage) pages.push_back(i);
    if (pages.empty()) pages.push_back(0);
    return pages;
}

} // namespace reader
