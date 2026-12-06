#!/usr/bin/env python3
"""Merge the flush into the existing EVT_BACKGROUND case."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

old = '''        case EVT_BACKGROUND:
            appDebug("background");
            g.cfg.save();
            break;
'''
new = '''        case EVT_BACKGROUND:
            appDebug("background");
            if (g.screen == SC_READER || g.screen == SC_READER_MENU) {
                saveReadingPosition();
                reportReadingProgress();  // the app is going away: the site keeps the place
            }
            g.cfg.save();
            break;
'''
if old not in text:
    raise SystemExit("existing EVT_BACKGROUND not found")
text = text.replace(old, new)

old2 = '''        case EVT_BACKGROUND:
            if (g.screen == SC_READER || g.screen == SC_READER_MENU) {
                saveReadingPosition();
                reportReadingProgress();
            }
            break;

'''
if old2 in text:
    text = text.replace(old2, "")

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("background flush merged")
