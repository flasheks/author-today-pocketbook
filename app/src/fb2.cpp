#include "fb2.h"

#include <zlib.h>

#include <cstring>

#include "util.h"

namespace fb2 {
namespace {

unsigned read16(const std::string &data, size_t pos) {
    if (pos + 2 > data.size()) return 0;
    return (unsigned char)data[pos] | ((unsigned char)data[pos + 1] << 8);
}

unsigned read32(const std::string &data, size_t pos) {
    if (pos + 4 > data.size()) return 0;
    return (unsigned)read16(data, pos) | ((unsigned)read16(data, pos + 2) << 16);
}

// Raw deflate (windowBits = -15) to a string.
bool inflateRaw(const std::string &in, std::string &out) {
    z_stream stream;
    memset(&stream, 0, sizeof(stream));
    if (inflateInit2(&stream, -15) != Z_OK) return false;
    stream.next_in = (Bytef *)const_cast<char *>(in.data());
    stream.avail_in = (uInt)in.size();
    char buffer[16384];
    int rc = Z_OK;
    while (rc == Z_OK) {
        stream.next_out = (Bytef *)buffer;
        stream.avail_out = sizeof(buffer);
        rc = inflate(&stream, Z_NO_FLUSH);
        size_t produced = sizeof(buffer) - stream.avail_out;
        if (produced) out.append(buffer, produced);
        if (rc == Z_STREAM_END) break;
    }
    inflateEnd(&stream);
    return rc == Z_STREAM_END;
}

// Minimal ZIP reader: central directory -> first .fb2 -> local header -> inflate/store.
bool unzipFirstFb2(const std::string &archive, std::string &xml, std::string &err) {
    size_t size = archive.size();
    if (size < 22) {
        err = "архив слишком короткий";
        return false;
    }
    size_t eocd = std::string::npos;
    for (size_t pos = size - 22 + 1; pos-- > 0;) {
        if (read32(archive, pos) == 0x06054b50) {
            eocd = pos;
            break;
        }
        if (size - pos > 66000) break;
    }
    if (eocd == std::string::npos) {
        err = "не нашёл оглавление zip";
        return false;
    }
    unsigned entries = read16(archive, eocd + 10);
    unsigned long long offset = read32(archive, eocd + 16);
    for (unsigned i = 0; i < entries; i++) {
        if (offset + 46 > size || read32(archive, (size_t)offset) != 0x02014b50) break;
        unsigned method = read16(archive, (size_t)offset + 10);
        unsigned long long compressed = read32(archive, (size_t)offset + 20);
        unsigned nameLen = read16(archive, (size_t)offset + 28);
        unsigned extraLen = read16(archive, (size_t)offset + 30);
        unsigned commentLen = read16(archive, (size_t)offset + 32);
        unsigned long long localOffset = read32(archive, (size_t)offset + 42);
        std::string name = archive.substr((size_t)offset + 46, nameLen);
        offset += 46 + nameLen + extraLen + commentLen;
        if (!util::endsWith(util::toLowerAscii(name), ".fb2")) continue;

        if (localOffset + 30 > size || read32(archive, (size_t)localOffset) != 0x04034b50) {
            err = "битый заголовок файла в архиве";
            return false;
        }
        size_t dataOffset = (size_t)localOffset + 30 +
                            read16(archive, (size_t)localOffset + 26) +
                            read16(archive, (size_t)localOffset + 28);
        if (dataOffset + compressed > size) {
            err = "файл в архиве обрезан";
            return false;
        }
        std::string payload = archive.substr(dataOffset, (size_t)compressed);
        if (method == 0) {
            xml = payload;
        } else if (method == 8) {
            xml.clear();
            if (!inflateRaw(payload, xml)) {
                err = "не удалось распаковать fb2";
                return false;
            }
        } else {
            err = "неизвестный способ сжатия в архиве";
            return false;
        }
        if (xml.find("FictionBook") == std::string::npos) {
            err = "в архиве не FB2";
            return false;
        }
        return true;
    }
    err = "в архиве нет fb2";
    return false;
}

std::string textOfFragment(const std::string &html) {
    std::string text = util::htmlUnescape(util::stripTags(html));
    return util::collapseSpaces(text);
}

std::string tagText(const std::string &block, const char *tag) {
    std::string openTag = std::string("<") + tag + ">";
    std::string closeTag = std::string("</") + tag + ">";
    size_t open = block.find(openTag);
    if (open == std::string::npos) return "";
    size_t close = block.find(closeTag, open);
    if (close == std::string::npos) return "";
    return textOfFragment(block.substr(open + openTag.size(), close - open - openTag.size()));
}

std::string titleOfSection(const std::string &section) {
    size_t open = section.find("<title>");
    if (open == std::string::npos) return "";
    size_t close = section.find("</title>", open);
    if (close == std::string::npos) return "";
    return textOfFragment(section.substr(open + 7, close - open - 7));
}

// Matching </section> for the <section> that starts at `open`.
size_t sectionEnd(const std::string &xml, size_t open) {
    size_t depth = 0;
    size_t pos = open;
    while (true) {
        size_t nextOpen = xml.find("<section", pos);
        size_t nextClose = xml.find("</section>", pos);
        if (nextClose == std::string::npos) return std::string::npos;
        if (nextOpen != std::string::npos && nextOpen < nextClose) {
            depth++;
            pos = nextOpen + 8;
        } else {
            depth--;
            pos = nextClose + 10;
            if (depth == 0) return nextClose;
        }
    }
}

std::string bodyText(const std::string &section) {
    std::string body = section;
    size_t open = body.find("<title>");
    if (open != std::string::npos) {
        size_t close = body.find("</title>", open);
        if (close != std::string::npos) body.erase(open, close + 8 - open);
    }
    std::string marked;
    marked.reserve(body.size());
    for (size_t i = 0; i < body.size();) {
        if (body.compare(i, 4, "</p>") == 0) {
            marked += "\n\n";
            i += 4;
        } else if (body.compare(i, 12, "<empty-line/") == 0) {
            marked += "\n\n";
            i += 12;
        } else {
            marked += body[i];
            i++;
        }
    }
    std::string text = textOfFragment(marked);
    std::string out;
    int newlines = 0;
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c == '\r') continue;
        if (c == '\n') {
            newlines++;
            if (newlines <= 2) out += c;
        } else {
            newlines = 0;
            out += c;
        }
    }
    return util::trim(out);
}

}  // namespace

bool readBookFile(const std::string &path, std::string &xml, std::string &err) {
    std::string data;
    if (!util::readFile(path, data) || data.empty()) {
        err = "не удалось прочитать файл: " + path;
        return false;
    }
    if (data.size() > 4 && (unsigned char)data[0] == 'P' && (unsigned char)data[1] == 'K') {
        return unzipFirstFb2(data, xml, err);
    }
    if (data.find("FictionBook") == std::string::npos) {
        err = "файл не похож на FB2";
        return false;
    }
    xml = data;
    return true;
}

bool parseFb2(const std::string &xml, ReaderBook &book, std::vector<std::string> &texts,
              std::string &err) {
    if (xml.find("FictionBook") == std::string::npos) {
        err = "это не FB2";
        return false;
    }
    book = ReaderBook();
    texts.clear();

    size_t info = xml.find("<title-info>");
    if (info != std::string::npos) {
        size_t end = xml.find("</title-info>", info);
        std::string block =
            end == std::string::npos ? xml.substr(info) : xml.substr(info, end - info);
        book.title = tagText(block, "book-title");
        std::string author;
        size_t a = block.find("<author>");
        while (a != std::string::npos) {
            size_t aEnd = block.find("</author>", a);
            if (aEnd == std::string::npos) break;
            std::string part = block.substr(a, aEnd - a);
            std::string full;
            const char *fields[] = {"first-name", "middle-name", "last-name"};
            for (size_t f = 0; f < 3; f++) {
                std::string value = tagText(part, fields[f]);
                if (value.empty()) continue;
                if (!full.empty()) full += " ";
                full += value;
            }
            if (!full.empty()) {
                if (!author.empty()) author += ", ";
                author += full;
            }
            a = block.find("<author>", aEnd);
        }
        book.author = author;
    }
    if (book.title.empty()) book.title = "Книга FB2";

    size_t body = xml.find("<body");
    size_t pos = body == std::string::npos ? 0 : body;
    int counter = 0;
    while (pos != std::string::npos) {
        size_t open = xml.find("<section", pos);
        if (open == std::string::npos) break;
        size_t close = sectionEnd(xml, open);
        if (close == std::string::npos) break;
        std::string section = xml.substr(open, close + 10 - open);
        std::string title = titleOfSection(section);
        std::string text = bodyText(section);
        if (!text.empty()) {
            ReaderChapter chapter;
            chapter.id = std::to_string(counter);
            chapter.title = title.empty() ? ("Глава " + std::to_string(counter + 1)) : title;
            chapter.textLength = (int)text.size();
            book.chapters.push_back(chapter);
            texts.push_back(text);
            counter++;
        }
        pos = close + 10;
    }
    if (book.chapters.empty()) {
        err = "в FB2 не нашлось текста";
        return false;
    }
    return true;
}

}  // namespace fb2
