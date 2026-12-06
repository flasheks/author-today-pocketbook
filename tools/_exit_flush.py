#!/usr/bin/env python3
"""Flush the reading position to the site when the app is hidden or closed."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

old = '''        case EVT_EXIT:
            g.cfg.save();
            break;
'''
new = '''        case EVT_EXIT:
            if (g.screen == SC_READER || g.screen == SC_READER_MENU) {
                saveReadingPosition();
                reportReadingProgress();  // best effort: the site keeps the place
            }
            g.cfg.save();
            break;

        case EVT_BACKGROUND:
            if (g.screen == SC_READER || g.screen == SC_READER_MENU) {
                saveReadingPosition();
                reportReadingProgress();
            }
            break;
'''
if old not in text:
    raise SystemExit("EVT_EXIT block not found")
text = text.replace(old, new)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("exit/background flush added")
