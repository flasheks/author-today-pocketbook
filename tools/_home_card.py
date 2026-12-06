#!/usr/bin/env python3
"""Home screen: the "continue reading" card above the buttons."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

old = '''void drawHome() {
    bool compact = g.height < 1400;
    int logoH = compact ? 150 : 200;
    int logoW = logoH;  // the mark is square
    int wordH = compact ? 70 : 86;
    int subH = 50;
    int bh = compact ? 95 : 130;
    int gap = compact ? 14 : 26;
    int buttonsH = 4 * bh + 3 * gap;
    int total = logoH + 12 + wordH + subH + 34 + buttonsH;
    int y = BAR_H + (g.height - BAR_H - total) / 2;
    if (y < BAR_H + 12) y = BAR_H + 12;
'''
new = '''void drawHome() {
    bool compact = g.height < 1400;
    int logoH = compact ? 150 : 200;
    int logoW = logoH;  // the mark is square
    int wordH = compact ? 70 : 86;
    int subH = 50;
    int bh = compact ? 95 : 130;
    int gap = compact ? 14 : 26;
    int buttonsH = 4 * bh + 3 * gap;
    Work lastWork;
    SavedPosition lastSaved;
    bool hasLast = buildLastWork(lastWork, lastSaved);
    int cardH = hasLast ? (compact ? 128 : 150) : 0;
    int cardGap = hasLast ? 24 : 0;
    int total = cardH + cardGap + logoH + 12 + wordH + subH + 34 + buttonsH;
    int y = BAR_H + (g.height - BAR_H - total) / 2;
    if (y < BAR_H + 12) y = BAR_H + 12;
'''
if old not in text:
    raise SystemExit("drawHome header not found")
text = text.replace(old, new)

old2 = '''    int bw = g.width - 2 * MARGIN;
    button(MARGIN, y, bw, bh, "Моя библиотека", A_TO_LIBRARY, true);
'''
new2 = '''    if (hasLast) {
        drawContinueCard(MARGIN, y, g.width - 2 * MARGIN, cardH, lastWork, lastSaved);
        y += cardH + cardGap;
    }

    int bw = g.width - 2 * MARGIN;
    button(MARGIN, y, bw, bh, "Моя библиотека", A_TO_LIBRARY, true);
'''
if old2 not in text:
    raise SystemExit("buttons block not found")
text = text.replace(old2, new2)

# action
old3 = "        case A_TOGGLE_GRID:"
new3 = '''        case A_CONTINUE: {
            Work work;
            SavedPosition saved;
            if (!buildLastWork(work, saved)) break;
            if (work.downloaded()) {
                openDownloadedBook(work);
            } else {
                openReader(work);
            }
            return;
        }
        case A_TOGGLE_GRID:'''
if old3 not in text:
    raise SystemExit("action anchor not found")
text = text.replace(old3, new3, 1)

# enum value
text = text.replace("    A_TOGGLE_GRID,", "    A_TOGGLE_GRID,\n    A_CONTINUE,", 1)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("home card wired")
