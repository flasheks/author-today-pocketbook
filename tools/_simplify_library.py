#!/usr/bin/env python3
"""Library rows/cells: tapping the cover or title opens the book, only "Скачать" stays."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

# ---- grid: one download button, tap on cover/title opens the book ----
old_grid = '''            text(x, y + gridCoverH + 6, cellW, 76, w.title, g.fontSmall, BLACK,
                 ALIGN_CENTER | VALIGN_TOP);
            const int buttonW = 170;
            const int buttonGap = 10;
            int buttonsX = x + (cellW - (2 * buttonW + buttonGap)) / 2;
            int buttonsY = y + gridCoverH + 88;
            button(buttonsX, buttonsY, buttonW, 52, "Читать", A_WORK_BASE + index, true,
                   g.fontSmall);
            button(buttonsX + buttonW + buttonGap, buttonsY, buttonW, 52,
                   w.downloaded() ? "Скачано" : "Скачать", A_DOWNLOAD_BASE + index, false,
                   g.fontSmall);
'''
new_grid = '''            text(x, y + gridCoverH + 6, cellW, 76, w.title, g.fontSmall, BLACK,
                 ALIGN_CENTER | VALIGN_TOP);
            // The cover and the title open the book; only the download stays a button.
            addHit(x, y, cellW, gridCoverH + 86, A_WORK_BASE + index);
            const int buttonW = 170;
            button(x + (cellW - buttonW) / 2, y + gridCoverH + 88, buttonW, 52,
                   w.downloaded() ? "Скачано" : "Скачать", A_DOWNLOAD_BASE + index, false,
                   g.fontSmall);
'''
if old_grid not in text:
    raise SystemExit("grid block not found")
text = text.replace(old_grid, new_grid)

# ---- list: no "Читать" button, row tap opens, download on the right ----
old_list = '''            int textX = coverX + coverW + 16;
            int textW = buttonX - 16 - textX;
            text(textX, y + 12, textW, 70, w.title, g.fontText, BLACK,
                 ALIGN_LEFT | VALIGN_MIDDLE);
            std::string sub = w.author.empty() ? ("#" + w.id) : (w.author + "  ·  #" + w.id);
            text(textX, y + 82, textW, 50, sub, g.fontSmall, DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
            if (w.downloaded()) {
                text(textX, y + 138, textW, 40, "есть в памяти ридера", g.fontSmall, DGRAY,
                     ALIGN_LEFT | VALIGN_MIDDLE);
            }
            button(buttonX, y + 18, buttonW, buttonH, "Читать", A_WORK_BASE + index, true,
                   g.fontSmall);
            button(buttonX, y + 110, buttonW, buttonH, w.downloaded() ? "Скачано" : "Скачать",
                   A_DOWNLOAD_BASE + index, false, g.fontSmall);
'''
new_list = '''            int textX = coverX + coverW + 16;
            int textW = buttonX - 16 - textX;
            text(textX, y + 12, textW, 70, w.title, g.fontText, BLACK,
                 ALIGN_LEFT | VALIGN_MIDDLE);
            std::string sub = w.author.empty() ? ("#" + w.id) : (w.author + "  ·  #" + w.id);
            text(textX, y + 82, textW, 50, sub, g.fontSmall, DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
            if (w.downloaded()) {
                text(textX, y + 138, textW, 40, "есть в памяти ридера", g.fontSmall, DGRAY,
                     ALIGN_LEFT | VALIGN_MIDDLE);
            }
            // Cover and title open the book (with the reader choice when downloaded).
            addHit(MARGIN, y, buttonX - 16 - MARGIN, rowH, A_WORK_BASE + index);
            button(buttonX, y + (rowH - buttonH) / 2, buttonW, buttonH,
                   w.downloaded() ? "Скачано" : "Скачать", A_DOWNLOAD_BASE + index, false,
                   g.fontSmall);
'''
if old_list not in text:
    raise SystemExit("list block not found")
text = text.replace(old_list, new_list)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("library interactions simplified")
