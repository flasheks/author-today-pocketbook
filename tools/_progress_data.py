#!/usr/bin/env python3
"""Store the reading progress (book percent, chapter, title) and show it on the home screen."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

# ---------------------------------------------------------------- save position
old_save = '''// the percent survives everything else and is what the site knows.
void saveReadingPosition() {
    if (g.rBook.workId.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    std::string chapterId = g.rBook.chapters[g.rChapter].id;
    char percent[32];
    snprintf(percent, sizeof(percent), "%.2f", readerChapterPercent());

    std::string data;
    std::string existing;
    if (util::readFile(g.cfg.readingPath(), existing)) {
        std::vector<std::string> lines = util::splitLines(existing);
        for (size_t i = 0; i < lines.size(); i++) {
            size_t tab = lines[i].find('\\t');
            if (tab == std::string::npos) continue;
            if (lines[i].substr(0, tab) == g.rBook.workId) continue;  // replaced below
            if (!lines[i].empty()) data += lines[i] + "\\n";
        }
    }
    data += g.rBook.workId + "\\t" + chapterId + "\\t" + std::to_string(g.rPage) + "\\t" +
            percent + "\\t" + std::to_string(g.rPages.size()) + "\\n";
    util::writeFile(g.cfg.readingPath(), data);
}

struct SavedPosition {
    std::string chapterId;
    int page = 0;
    double percent = -1;   // -1 when the file has the old three-field format
    int totalPages = 0;    // 0 when unknown
};
'''

new_save = '''// Book progress: chapters differ in length, so the position inside the book is the
// share of the text already read (the same number the site gets).
double readerWorkPercent() {
    if (g.rChapter >= g.rBook.chapters.size()) return 0;
    double total = 0;
    double before = 0;
    for (size_t i = 0; i < g.rBook.chapters.size(); i++) {
        double length = g.rBook.chapters[i].textLength > 0 ? (double)g.rBook.chapters[i].textLength
                                                           : 1.0;
        total += length;
        if (i < g.rChapter) before += length;
    }
    double current = g.rBook.chapters[g.rChapter].textLength > 0
                         ? (double)g.rBook.chapters[g.rChapter].textLength
                         : 1.0;
    double percent = total > 0 ? (before + current * readerChapterPercent() / 100.0) / total * 100.0
                               : 0.0;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    return percent;
}

struct SavedPosition {
    std::string chapterId;
    int page = 0;
    double percent = -1;     // -1 when the file has the old three-field format
    int totalPages = 0;      // 0 when unknown
    long long updatedAt = 0; // epoch seconds of the last save (0 for old records)
    int chapterIndex = 0;
    int chapterCount = 0;
    double bookPercent = -1;
    std::string chapterTitle;
    std::string workTitle;
    std::string author;
};

// Tab-separated: id, chapterId, page, chapterPercent, totalPages, updatedAt,
// chapterIndex, chapterCount, bookPercent, chapterTitle, workTitle, author.
std::string positionField(const std::string &line, size_t index) {
    size_t start = 0;
    for (size_t i = 0; i < index; i++) {
        start = line.find('\\t', start);
        if (start == std::string::npos) return "";
        start++;
    }
    size_t end = line.find('\\t', start);
    return end == std::string::npos ? line.substr(start) : line.substr(start, end - start);
}

bool parsePositionLine(const std::string &line, std::string &workId, SavedPosition &saved) {
    if (line.empty()) return false;
    workId = positionField(line, 0);
    if (workId.empty()) return false;
    saved.chapterId = positionField(line, 1);
    saved.page = std::atoi(positionField(line, 2).c_str());
    std::string percent = positionField(line, 3);
    saved.percent = percent.empty() ? -1 : std::atof(percent.c_str());
    saved.totalPages = std::atoi(positionField(line, 4).c_str());
    saved.updatedAt = std::atoll(positionField(line, 5).c_str());
    saved.chapterIndex = std::atoi(positionField(line, 6).c_str());
    saved.chapterCount = std::atoi(positionField(line, 7).c_str());
    std::string book = positionField(line, 8);
    saved.bookPercent = book.empty() ? -1 : std::atof(book.c_str());
    saved.chapterTitle = positionField(line, 9);
    saved.workTitle = positionField(line, 10);
    saved.author = positionField(line, 11);
    return true;
}

// Tabs would break the format; titles do not contain them in practice.
std::string positionSafe(const std::string &value) {
    std::string out = value;
    for (size_t i = 0; i < out.size(); i++) {
        if (out[i] == '\\t' || out[i] == '\\n') out[i] = ' ';
    }
    return out;
}

// the percent survives everything else and is what the site knows.
void saveReadingPosition() {
    if (g.rBook.workId.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    std::string chapterId = g.rBook.chapters[g.rChapter].id;
    char chapterPercent[32];
    snprintf(chapterPercent, sizeof(chapterPercent), "%.2f", readerChapterPercent());
    char bookPercent[32];
    snprintf(bookPercent, sizeof(bookPercent), "%.2f", readerWorkPercent());

    std::string data;
    std::string existing;
    if (util::readFile(g.cfg.readingPath(), existing)) {
        std::vector<std::string> lines = util::splitLines(existing);
        for (size_t i = 0; i < lines.size(); i++) {
            size_t tab = lines[i].find('\\t');
            if (tab == std::string::npos) continue;
            if (lines[i].substr(0, tab) == g.rBook.workId) continue;  // replaced below
            if (!lines[i].empty()) data += lines[i] + "\\n";
        }
    }
    data += g.rBook.workId + "\\t" + chapterId + "\\t" + std::to_string(g.rPage) + "\\t" +
            chapterPercent + "\\t" + std::to_string(g.rPages.size()) + "\\t" +
            std::to_string((long long)time(nullptr)) + "\\t" + std::to_string(g.rChapter) + "\\t" +
            std::to_string(g.rBook.chapters.size()) + "\\t" + bookPercent + "\\t" +
            positionSafe(g.rBook.chapters[g.rChapter].title) + "\\t" +
            positionSafe(g.rBook.title) + "\\t" + positionSafe(g.rBook.author) + "\\n";
    util::writeFile(g.cfg.readingPath(), data);
}
'''
if old_save not in text:
    raise SystemExit("save block not found")
text = text.replace(old_save, new_save)

# ---------------------------------------------------------------- load position
old_load = '''bool loadReadingPosition(const std::string &workId, SavedPosition &saved) {
    std::string data;
    if (!util::readFile(g.cfg.readingPath(), data)) return false;
    std::vector<std::string> lines = util::splitLines(data);
    for (size_t i = 0; i < lines.size(); i++) {
        size_t t1 = lines[i].find('\\t');
        if (t1 == std::string::npos) continue;
        if (lines[i].substr(0, t1) != workId) continue;
        size_t t2 = lines[i].find('\\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        saved.chapterId = lines[i].substr(t1 + 1, t2 - t1 - 1);
        size_t t3 = lines[i].find('\\t', t2 + 1);
        saved.page = std::atoi(
            lines[i].substr(t2 + 1, t3 == std::string::npos ? std::string::npos : t3 - t2 - 1).c_str());
        if (t3 == std::string::npos) return true;
        size_t t4 = lines[i].find('\\t', t3 + 1);
        saved.percent = std::atof(
            lines[i].substr(t3 + 1, t4 == std::string::npos ? std::string::npos : t4 - t3 - 1).c_str());
        if (t4 != std::string::npos) saved.totalPages = std::atoi(lines[i].substr(t4 + 1).c_str());
        return true;
    }
    return false;
}
'''
new_load = '''bool loadReadingPosition(const std::string &workId, SavedPosition &saved) {
    std::string data;
    if (!util::readFile(g.cfg.readingPath(), data)) return false;
    std::vector<std::string> lines = util::splitLines(data);
    for (size_t i = 0; i < lines.size(); i++) {
        std::string id;
        SavedPosition parsed;
        if (!parsePositionLine(lines[i], id, parsed)) continue;
        if (id != workId) continue;
        saved = parsed;
        return true;
    }
    return false;
}

// The book read most recently (newest updatedAt) - shown on the home screen.
bool lastReadPosition(std::string &workId, SavedPosition &saved) {
    std::string data;
    if (!util::readFile(g.cfg.readingPath(), data)) return false;
    std::vector<std::string> lines = util::splitLines(data);
    long long newest = -1;
    for (size_t i = 0; i < lines.size(); i++) {
        std::string id;
        SavedPosition parsed;
        if (!parsePositionLine(lines[i], id, parsed)) continue;
        if (parsed.updatedAt < newest) continue;
        newest = parsed.updatedAt;
        workId = id;
        saved = parsed;
    }
    return newest >= 0 && !workId.empty();
}
'''
if old_load not in text:
    raise SystemExit("load block not found")
text = text.replace(old_load, new_load)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("reading position extended")
