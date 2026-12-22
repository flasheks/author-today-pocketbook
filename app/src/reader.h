// Online reading of author.today works (the site's HTML reader).
//
// The site's reader is a JS application, but everything needed is available as
// plain HTTP:
//   GET /reader/<workId>                 -> HTML with an embedded JS object:
//        {workTitle, authorName, protection:true, chapterId:<last read>,
//         chapters:[{"id":…,"title":"Глава 1","textLength":…}, …]}
//        plus app.setOptions({ …, userId: 192725, … })
//   GET /reader/<workId>/chapter?id=<id> -> JSON {"data":{"text":"…"}} where `text`
//        is XOR-obfuscated per UTF-16 unit and the key is
//        reverse(Reader-Secret header) + "@_@" + userId.
//
// This file has no network and no UI: it is pure parsing/conversion, so the host
// tests can feed saved pages and the device only draws what it gets.
#pragma once

#include <functional>
#include <string>
#include <vector>

struct ReaderChapter {
    std::string id;
    std::string title;
    int textLength = 0;
};

struct ReaderBook {
    std::string workId;
    std::string title;
    std::string author;
    std::string userId;          // app.userId: part of the chapter key
    std::string sessionId;       // reader session: needed to report the position
    std::string startChapterId;  // chapterId the site suggests to continue from
    double startProgress = 0;    // chapterProgress from the page, percent 0..100
    std::vector<ReaderChapter> chapters;

    // Index of startChapterId in chapters, 0 when unknown.
    size_t startIndex() const;
};

namespace reader {

// Parses the reader page: title, author, userId, chapter list, start chapter.
bool parseBookPage(const std::string &html, ReaderBook &book);

// Decodes {"data":{"text":"…"}} using the Reader-Secret header and the user id.
// Returns the chapter HTML (the site's own markup) or "" when there is no text.
std::string decodeChapter(const std::string &json, const std::string &secret,
                          const std::string &userId);

// First string in the "messages" array of the site's JSON ("" when absent).
std::string firstMessage(const std::string &json);

// Chapter HTML -> plain text: block tags become paragraph breaks, inline tags are
// dropped, entities decoded, spaces collapsed. Paragraphs are separated by "\n\n".
std::string htmlToText(const std::string &html);

// One laid-out line. `paragraphStart` is true for the first line of a paragraph:
// the reader draws it with a first-line indent and no blank line in between.
struct TextLine {
    std::string text;
    bool paragraphStart = false;
    bool heading = false;  // chapter title line, drawn with the bold font
};

// Greedy word wrap with a first-line indent. `measure` returns the rendered width
// of a string in pixels; `indentWidth` is reserved at the start of every paragraph.
typedef std::function<int(const std::string &)> MeasureFn;
std::vector<TextLine> wrapText(const std::string &text, int maxWidth, int indentWidth,
                               const MeasureFn &measure);

// Maps a chapter of a local book (FB2) to the site's chapter list: by title when the
// titles match, otherwise proportionally. Returns 0 for an empty site list.
size_t mapChapter(const std::vector<ReaderChapter> &local, size_t localIndex,
                  const std::vector<ReaderChapter> &site);

// Character-based position inside a chapter (0..100): the share of the chapter text
// before the given line. It depends only on the text, not on the wrapping, so a
// position from another device lands on the same text.
double chapterPercentAtLine(const std::vector<TextLine> &lines, size_t line);

// The page (index into `pages`) that contains the given chapter percent: the last page
// whose first line starts at or before the target character offset.
size_t pageFromChapterPercent(const std::vector<TextLine> &lines, const std::vector<size_t> &pages,
                              double percent);

// Line indexes of page starts for a fixed number of lines per page (>= 1).
std::vector<size_t> paginate(const std::vector<TextLine> &lines, int linesPerPage);

} // namespace reader
