#!/usr/bin/env python3
"""More air in the home card: a gap above the progress bar and before the bottom edge."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

old = '''void drawContinueCard(int x, int y, int w, int h, const Work &work, const SavedPosition &saved) {
    DrawRect(x, y, w, h, BLACK);
    const int coverW = 60;
    const int coverH = 80;
    int coverY = y + (h - coverH) / 2;
    ibitmap *cover = coverBitmap(work.id);
    if (cover) {
        StretchBitmap(x + 12, coverY, coverW, coverH, cover, 0);
    } else {
        DrawRect(x + 12, coverY, coverW, coverH, LGRAY);
    }
    int textX = x + 12 + coverW + 16;
    int textW = w - (textX - x) - 24;
    text(textX, y + 14, textW, 50, "Продолжить чтение", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    std::string title = work.title.empty() ? ("Книга #" + work.id) : work.title;
    text(textX, y + 58, textW, 46, title, g.fontText, BLACK, ALIGN_LEFT | VALIGN_MIDDLE);
    std::string progress = homeProgressLabel(saved);
    if (!progress.empty()) {
        text(textX, y + 100, textW, 38, progress, g.fontSmall, DGRAY,
             ALIGN_LEFT | VALIGN_MIDDLE);
    }
    if (saved.bookPercent >= 0) {
        int barY = y + h - 16;
        int barW = w - 24;
        DrawRect(x + 12, barY, barW, 8, LGRAY);
        int fill = (int)(barW * saved.bookPercent / 100.0);
        if (fill > 0) FillArea(x + 12, barY, fill, 8, BLACK);
    }
    addHit(x, y, w, h, A_CONTINUE);
}
'''
new = '''void drawContinueCard(int x, int y, int w, int h, const Work &work, const SavedPosition &saved) {
    DrawRect(x, y, w, h, BLACK);

    // The progress bar sits above the bottom edge with its own margin, so it reads as a
    // separate field and never touches the frame or the text above it.
    const int barMargin = 22;   // space below the bar
    const int barHeight = 8;
    const int barGap = 18;      // space between the text block and the bar
    int barY = y + h - barMargin - barHeight;
    int contentBottom = barY - barGap;

    const int coverW = 60;
    const int coverH = 80;
    int contentH = contentBottom - y;
    int coverY = y + (contentH - coverH) / 2;
    if (coverY < y + 6) coverY = y + 6;
    ibitmap *cover = coverBitmap(work.id);
    if (cover) {
        StretchBitmap(x + 12, coverY, coverW, coverH, cover, 0);
    } else {
        DrawRect(x + 12, coverY, coverW, coverH, LGRAY);
    }

    int textX = x + 12 + coverW + 16;
    int textW = w - (textX - x) - 24;
    std::string title = work.title.empty() ? ("Книга #" + work.id) : work.title;
    std::string progress = homeProgressLabel(saved);
    // The text block is vertically centred in the space above the bar.
    int blockH = 40 + 44 + (progress.empty() ? 0 : 34);
    int textY = y + (contentH - blockH) / 2;
    if (textY < y + 6) textY = y + 6;
    text(textX, textY, textW, 40, "Продолжить чтение", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    text(textX, textY + 40, textW, 44, title, g.fontText, BLACK, ALIGN_LEFT | VALIGN_MIDDLE);
    if (!progress.empty()) {
        text(textX, textY + 84, textW, 34, progress, g.fontSmall, DGRAY,
             ALIGN_LEFT | VALIGN_MIDDLE);
    }

    if (saved.bookPercent >= 0) {
        int barW = w - 24;
        DrawRect(x + 12, barY, barW, barHeight, LGRAY);
        int fill = (int)(barW * saved.bookPercent / 100.0);
        if (fill > 0) FillArea(x + 12, barY, fill, barHeight, BLACK);
    }
    addHit(x, y, w, h, A_CONTINUE);
}
'''
if old not in text:
    raise SystemExit("drawContinueCard not found")
text = text.replace(old, new)

old = '''    int cardH = hasLast ? (compact ? 128 : 150) : 0;'''
new = '''    // Card: cover + three text lines + the progress bar with bottom padding.
    int cardH = hasLast ? (compact ? 172 : 196) : 0;'''
if old not in text:
    raise SystemExit("cardH line not found")
text = text.replace(old, new)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("home card spacing updated")
