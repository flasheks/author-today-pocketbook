#!/usr/bin/env python3
"""Replace the library item loop with a list/grid renderer."""
import io
import re

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

START = "    // Row: cover | title + author | "
END = "        y += rowH;\n    }\n"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

start = text.find(START)
if start < 0:
    raise SystemExit("start marker not found")
end = text.find(END, start)
if end < 0:
    raise SystemExit("end marker not found")
end += len(END)

new = '''    // Two layouts over the same data: rows (cover, title, buttons) or a cover grid.
    int first = ui::firstIndex(g.page, perPage);
    if (g.gridMode) {
        const int columns = 3;
        const int gapX = 16;
        const int cellW = (g.width - 2 * MARGIN - (columns - 1) * gapX) / columns;
        const int cellH = libraryRowHeight();
        const int gridCoverW = 150;
        const int gridCoverH = 200;
        for (int i = 0; i < perPage; i++) {
            int index = first + i;
            if (index >= (int)g.works.size()) break;
            const Work &w = g.works[index];
            int column = i % columns;
            int row = i / columns;
            int x = MARGIN + column * (cellW + gapX);
            int y = listTop + row * cellH;

            int coverX = x + (cellW - gridCoverW) / 2;
            DrawRect(coverX, y, gridCoverW, gridCoverH, LGRAY);
            ibitmap *cover = coverBitmap(w.id);
            if (cover) {
                StretchBitmap(coverX + 1, y + 1, gridCoverW - 2, gridCoverH - 2, cover, 0);
            }
            addHit(coverX, y, gridCoverW, gridCoverH, A_WORK_BASE + index);
            text(x, y + gridCoverH + 6, cellW, 76, w.title, g.fontSmall, BLACK,
                 ALIGN_CENTER | VALIGN_TOP);
            int buttonW = 150;
            button(x + (cellW - buttonW) / 2, y + gridCoverH + 84, buttonW, 52,
                   w.downloaded() ? "Скачано" : "Скачать", A_DOWNLOAD_BASE + index, false,
                   g.fontSmall);
        }
    } else {
        int y = listTop;
        int rowH = libraryRowHeight();
        const int coverW = 96;
        const int coverH = 128;
        const int buttonW = 190;
        const int buttonH = 80;
        const int buttonX = g.width - MARGIN - buttonW;
        for (int i = 0; i < perPage; i++) {
            int index = first + i;
            if (index >= (int)g.works.size()) break;
            const Work &w = g.works[index];
            int coverX = MARGIN + 4;
            int coverY = y + (rowH - coverH) / 2;
            DrawRect(coverX, coverY, coverW, coverH, LGRAY);
            ibitmap *cover = coverBitmap(w.id);
            if (cover) {
                StretchBitmap(coverX + 1, coverY + 1, coverW - 2, coverH - 2, cover, 0);
            }
            int textX = coverX + coverW + 16;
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
            DrawLine(MARGIN, y + rowH, g.width - MARGIN, y + rowH, LGRAY);
            y += rowH;
        }
    }
'''

text = text[:start] + new + text[end:]
with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("library renderer replaced")
