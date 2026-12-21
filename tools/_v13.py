#!/usr/bin/env python3
"""1.3: trim long release notes in the update dialog; bump the version."""
import io

MAIN = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"
text = io.open(MAIN, encoding="utf-8").read()

# version bump
text = text.replace('const char *kVersion = "1.2";', 'const char *kVersion = "1.3";')

# trim the notes shown in the confirmation dialog (a long changelog overflows it)
old = '''    std::string question =
        "Доступна версия " + info.version + " (у вас " + kVersion + ").";
    if (!info.notes.empty()) question += "\\n\\n" + info.notes;
'''
new = '''    std::string question =
        "Доступна версия " + info.version + " (у вас " + kVersion + ").";
    if (!info.notes.empty()) {
        // A long changelog does not fit the dialog: keep the first few lines.
        std::string notes = info.notes;
        if (notes.size() > 320) notes = notes.substr(0, 317) + "...";
        question += "\\n\\n" + notes;
    }
'''
if old not in text:
    raise SystemExit("dialog block not found")
text = text.replace(old, new)
io.open(MAIN, "w", encoding="utf-8").write(text)
print("1.3: notes trimmed, version bumped")
