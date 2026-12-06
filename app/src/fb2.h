// Local FB2 books (downloaded from the site) for the built-in reader.
//
// The site's download endpoint returns a ZIP with one .fb2 file inside, so this module
// also unpacks it (deflate via zlib). FB2 is XML: <body><section><title>…</title>
// <p>…</p>…</section>…</body>. Every section becomes a chapter of the reader.
#pragma once

#include <string>
#include <vector>

#include "reader.h"

namespace fb2 {

// Reads a book file: plain .fb2 or a .zip with an .fb2 inside. XML text on success.
bool readBookFile(const std::string &path, std::string &xml, std::string &err);

// Parses FB2 XML into a ReaderBook (ids are "0".."N", no session: progress is local)
// and the plain text of every chapter.
bool parseFb2(const std::string &xml, ReaderBook &book, std::vector<std::string> &texts,
              std::string &err);

}  // namespace fb2
