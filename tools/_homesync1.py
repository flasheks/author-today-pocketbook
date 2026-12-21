#!/usr/bin/env python3
"""Home card follows the site: if another device read further, the card switches to it."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

# ---- move SavedPosition above AppState so the state can hold one
start = text.find("struct SavedPosition {")
if start < 0:
    raise SystemExit("SavedPosition not found")
end = text.find("};", start)
if end < 0:
    raise SystemExit("SavedPosition end not found")
block = text[start:end + 2]
text = text[:start] + text[end + 2:]

anchor = "struct AppState {"
pos = text.find(anchor)
if pos < 0:
    raise SystemExit("AppState not found")
text = text[:pos] + block + "\n\n" + text[pos:]

# ---- state fields
old = '''    // Online reader state (the site's reader, see reader.h).
'''
new = '''    // Home card resolved against the site: another device may be further in another book.
    bool homeSiteCardValid = false;
    Work homeSiteWork;
    SavedPosition homeSiteSaved;
    time_t homeSyncAt = 0;

    // Online reader state (the site's reader, see reader.h).
'''
if old not in text:
    raise SystemExit("state anchor 2 not found")
text = text.replace(old, new, 1)

# ---- buildLastWork prefers the site card
old = '''bool buildLastWork(Work &work, SavedPosition &saved) {
    std::string id;
    if (!lastReadPosition(id, saved)) return false;
'''
new = '''bool buildLastWork(Work &work, SavedPosition &saved) {
    if (g.homeSiteCardValid) {
        work = g.homeSiteWork;
        saved = g.homeSiteSaved;
        return true;
    }
    std::string id;
    if (!lastReadPosition(id, saved)) return false;
'''
if old not in text:
    raise SystemExit("buildLastWork anchor not found")
text = text.replace(old, new)

# ---- a local save means the e-reader is the current reader again
old = '''void saveReadingPosition() {
    if (g.rBook.workId.empty() || g.rChapter >= g.rBook.chapters.size()) return;
'''
new = '''void saveReadingPosition() {
    if (g.rBook.workId.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    g.homeSiteCardValid = false;  // reading here: the local position is the newest
'''
if old not in text:
    raise SystemExit("saveReadingPosition anchor not found")
text = text.replace(old, new)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("state + buildLastWork patched")
