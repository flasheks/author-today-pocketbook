// Host-side sanity tests for the pure-logic helpers (no InkView, no curl).
// Build & run: bash scripts/test_util.sh
#include <cassert>
#include <cstdio>
#include <string>

#include "../app/src/util.h"

static int failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);           \
            failures++;                                                      \
        }                                                                    \
    } while (0)

int main() {
    const std::string ru = "Без страха и упрёка — 8";

    CHECK(util::trim("  ab \n") == "ab");
    CHECK(util::startsWith("hello", "he"));
    CHECK(util::endsWith("book.fb2", ".fb2"));
    CHECK(util::findCI("Content-Type: text/html", "content-type") == 0);

    CHECK(util::htmlUnescape("a &amp; b &lt;c&gt; &#39;d&#39; &quot;e&quot;") == "a & b <c> 'd' \"e\"");
    CHECK(util::htmlUnescape("&#1063;&#1077;&#1093;&#1086;&#1074;") == "Чехов");
    CHECK(util::htmlUnescape("&#x41F;&#x443;&#x448;") == "Пуш");
    CHECK(util::stripTags("<b>Жирный</b> и <i>курсив</i>") == "Жирный и курсив");
    CHECK(util::collapseSpaces("  a \n\t b  ") == "a b");

    // Cyrillic titles must become readable ASCII file names.
    std::string slug = util::slugify(ru, 80);
    CHECK(slug == "bez-straha-i-upreka-8");
    CHECK(util::slugify("Печатница. Дело чести") == "pechatnica-delo-chesti");
    CHECK(util::slugify("Мастер Трав XIV").find("master-trav-xiv") == 0);
    CHECK(util::slugify("...", 10).empty());

    CHECK(util::urlEncode("a b&c=d/е") == "a%20b%26c%3Dd%2F%D0%B5");
    CHECK(util::urlDecode("a%20b%26c") == "a b&c");

    CHECK(util::pluralBooks(0) == "книг");
    CHECK(util::pluralBooks(1) == "книга");
    CHECK(util::pluralBooks(2) == "книги");
    CHECK(util::pluralBooks(4) == "книги");
    CHECK(util::pluralBooks(5) == "книг");
    CHECK(util::pluralBooks(11) == "книг");
    CHECK(util::pluralBooks(21) == "книга");
    CHECK(util::pluralBooks(22) == "книги");
    CHECK(util::pluralBooks(111) == "книг");
    CHECK(util::formatBytes(999) == "999 B");
    CHECK(util::formatBytes(2048).find("KB") != std::string::npos);
    CHECK(util::basenameOf("/mnt/ext1/Books/a.fb2") == "a.fb2");

    if (failures == 0) {
        printf("all util tests passed\n");
        return 0;
    }
    printf("%d failure(s)\n", failures);
    return 1;
}
