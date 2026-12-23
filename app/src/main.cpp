// Author.Today client for PocketBook (InkView application).
//
// The app logs into author.today, shows the user's library, downloads purchased
// books as FB2/EPUB into /mnt/ext1/Books/AuthorToday and hands them over to the
// built-in reader.

#include <inkview.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <cmath>
#include <cstring>
#include <ctime>
#include <map>
#include <ctime>
#include <string>
#include <vector>

#include "ata.h"
#include "config.h"
#include "fb2.h"
#include "paging.h"
#include "reader.h"
#include "util.h"
#include "http.h"
#ifdef AT_PUBKEY_HEADER
#include AT_PUBKEY_HEADER
#else
#include "release_key.h"
#endif
#include "update.h"

namespace {

enum Screen {
    SC_HOME,
    SC_LOGIN,
    SC_LIBRARY,
    SC_SETTINGS,
    SC_READER,
    SC_CHAPTERS,
    SC_READER_MENU,
    SC_READER_STATUS,
    SC_INFO
};

enum Action {
    A_NONE = 0,
    A_TO_HOME,
    A_TO_LOGIN,
    A_TO_LIBRARY,
    A_SYNC,
    A_TO_SETTINGS,
    A_QUIT,
    A_BACK,
    A_DO_LOGIN,
    A_EDIT_LOGIN,
    A_EDIT_PASS,
    A_EDIT_CODE,
    A_PAGE_PREV,
    A_PAGE_NEXT,
    A_ADD_BY_ID,
    A_SHELF_ALL,
    A_SHELF_READING,
    A_SHELF_FINISHED,
    A_SHELF_SAVED,
    A_SHELF_DISLIKED,
    A_SHELF_DOWNLOADED,
    A_TOGGLE_GRID,
    A_CONTINUE,
    A_CHECK_UPDATE,
    A_TOGGLE_FORMAT,
    A_LOGOUT,
    A_READ_PREV,
    A_READ_NEXT,
    A_READ_TOC,
    A_READ_BACK,
    A_TOC_BACK,
    A_MENU,
    A_MENU_RESUME,
    A_MENU_TOC,
    A_MENU_STATUS,
    A_MENU_LIBRARY,
    A_MENU_EXIT_APP,
    A_MENU_BACK,
    A_MENU_SETTINGS,
    A_FONT_PICK,
    A_FONT_MINUS,
    A_FONT_PLUS,
    A_LINE_MINUS,
    A_LINE_PLUS,
    A_SYSTEM_PANEL,
    A_BAR,
    A_INFO_CLOSE,
    A_INFO_PREV,
    A_INFO_NEXT,
    A_PAGE_NUM_BASE = 300,  // + page index: clickable page numbers of the list
    A_STATUS_BASE = 400,   // + 0..3: reading / finished / saved / disliked
    A_WORK_BASE = 1000,
    A_TOC_BASE = 2000,
    A_DOWNLOAD_BASE = 3000,
    A_INFO_BASE = 5000
};

struct Hit {
    irect rect;
    int action;
};

struct SavedPosition {
    std::string chapterId;
    int page = 0;
    double percent = -1;     // -1 when the file has the old three-field format
    int totalPages = 0;      // 0 when unknown
    long long updatedAt = 0; // epoch seconds of the last save (0 for old records)
    int chapterIndex = 0;
    int chapterCount = 0;
    double bookPercent = -1;
    std::string chapterTitle;
    std::string workTitle;
    std::string author;
};

struct AppState {
    Config cfg;
    AuthorToday ata;
    std::vector<Work> works;
    std::string userName;
    std::string status;
    std::string diagNet;
    std::string libraryState = "reading";  // current shelf: reading/saved/finished/disliked
    bool settingsFromReader = false;  // "Назад" in Settings returns to the book
    bool debug = false;               // verbose log + screen capture (a "debug" file)
    bool gridMode = false;            // library: cover grid instead of rows
    bool rLocal = false;              // reader shows a downloaded FB2, not the site
    std::vector<std::string> rLocalTexts;  // chapter texts of the local book
    std::vector<ReaderChapter> rSiteChapters;  // site chapters for a local book (sync)
    time_t lastProgressReport = 0;    // throttle for page-turn reports
    // Last position the site is known to have (from its reader page or our last push).
    bool sitePositionKnown = false;
    size_t siteChapterIndex = 0;
    double siteChapterPercent = 0;
    ibitmap *logo = nullptr;          // author.today mark for the home screen
    std::map<std::string, ibitmap *> covers;  // decoded book covers by work id
    // Work info (cycle + annotation): cached per work, shown in the library and on
    // the annotation screen.
    std::map<std::string, WorkInfo> infoCache;
    std::map<std::string, bool> infoFailed;  // failed this run: do not retry in a loop
    Work infoWork;
    std::string infoSeries;
    std::string infoText;
    std::vector<reader::TextLine> infoLines;
    std::vector<size_t> infoPages;
    size_t infoPage = 0;
    int infoReturnScreen = SC_LIBRARY;
    std::string loginField;
    std::string passField;
    std::string codeField;
    Screen screen = SC_HOME;
    int page = 0;
    int editTarget = 0;
    int width = 0;
    int height = 0;
    int realW = 1264;                    // physical screen (ScreenWidth/ScreenHeight)
    int realH = 1680;
    int uiScale = 100;                   // real pixels per 100 layout units
    bool initialized = false;
    std::vector<Hit> hits;
    ifont *fontTitle = nullptr;
    ifont *fontBig = nullptr;
    ifont *fontText = nullptr;
    ifont *fontSmall = nullptr;

    // Home card resolved against the site: another device may be further in another book.
    Http updateHttp;                  // GitHub requests (updates), separate cookie handle
    bool homeSiteCardValid = false;
    bool netSetupDeclined = false;  // Wi-Fi setup offered once per run
    bool netWakeTried = false;  // silent reconnect attempted this offline episode
    int updateRetry = 0;  // automatic update check retries
    int progressRetries = 0;  // background retries for reporting the reading position
    Work homeSiteWork;
    SavedPosition homeSiteSaved;
    time_t homeSyncAt = 0;
    int homeSyncRetries = 0;          // background wake retries for the home sync
    bool netWakeStarted = false;      // NetConnectAsync was started in the background

    // Online reader state (the site's reader, see reader.h).
    ReaderBook rBook;
    std::string rText;              // current chapter as plain text
    std::vector<reader::TextLine> rLines;  // wrapped lines (with paragraph marks)
    std::vector<size_t> rPages;     // start line of every page
    size_t rChapter = 0;
    size_t rPage = 0;
    int tocPage = 0;
    ifont *fontReader = nullptr;
    ifont *fontReaderBold = nullptr;  // chapter headings
};

AppState g;

// Layout units -> real pixels. The layout is written for the Era (1264x1680); on a
// 6" screen (758x1024) the scale is 60 and the same layout is drawn 0.6x.
int px(int v) { return (v * g.uiScale + 50) / 100; }

// Font sizes follow the scale, but not below 66% of the Era size (legibility on 6").
int scaledFontSize(int base) {
    int size = px(base);
    int floorSize = base * 66 / 100;
    return size < floorSize ? floorSize : size;
}

// The reading text keeps at least 80% of the Era size: 44 pt -> 35 px on a 6" screen.
int scaledReaderFontSize(int base) {
    int size = px(base);
    int floorSize = base * 80 / 100;
    return size < floorSize ? floorSize : size;
}
char g_editBuffer[256];
const char *kVersion = "1.6_b1";

const int MARGIN = 40;
// A system-style strip on every screen: clock on the left, the shade arrow on the
// right. It replaces the swipe gesture, which the firmware does not deliver reliably.
const int BAR_H = 64;

void refresh();
void syncLibrary();
void drawInfoScreen();
void openWorkInfo(size_t index);
void onInfoFetchTimer();
void scheduleInfoFetch();
const WorkInfo &workInfoFor(const std::string &id);
void captureScreen(const char *tag);
void ensureCoversForPage();
ibitmap *coverBitmap(const std::string &id);
void onLinkLocalBookTimer();
void onHomeSyncTimer();
void onUpdateCheckTimer();
void checkUpdatesInteractive();
void onProgressReportTimer();
void requestProgressRetry();
bool wakeNetworkInBackground();
void showBusy(const std::string &title, const std::string &subtitle);
void openLocalBook(const Work &work);
void openDownloadedBook(const Work &work);
void applyReaderStyleChange();
void updateLocalWorkState(const std::string &workId, const std::string &state);
void onIdTyped(char *value);
void openReader(const Work &work);

// Device-side trace: the only way to debug a launch on the reader is a file on
// the user partition, read later over USB.
void appLog(const std::string &line) {
    FILE *f = fopen(g.cfg.debugLogPath().c_str(), "a");
    if (!f) return;
    time_t now = time(nullptr);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tmv);
    fprintf(f, "[%s] app: %s\n", stamp, line.c_str());
    fclose(f);
}
// Verbose diagnostics (touches, events, layout, captures) are written only when a
// "debug" file exists in the state directory: a release build keeps a quiet log.
void appDebug(const std::string &line) {
    if (g.debug) appLog(line);
}

ifont *openFontSafe(const char *name, int size) {
    ifont *font = OpenFont(name, size, 1);
    if (!font) font = OpenFont(DEFAULTFONT, size, 1);
    return font;
}

// Reader text: 44 px with 1.2 line spacing (OpenFontEx sets the line height), so the
// page stays airy without losing lines.
ifont *openReaderFont();

ifont *openReaderFontBold() {
    int size = g.cfg.readerFontSize;
    if (size < 28 || size > 80) size = 44;
    int spacing = g.cfg.readerLineSpacing;
    if (spacing < 100 || spacing > 200) spacing = 120;
    const int realSize = scaledReaderFontSize(size);
    const int lineHeight = (realSize * spacing + 50) / 100;
    ifont *font = OpenFontEx(DEFAULTFONTB, realSize, lineHeight, 1);
    if (!font) font = OpenFont(DEFAULTFONTB, realSize, 1);
    return font ? font : openReaderFont();
}

ifont *openReaderFont() {
    int size = g.cfg.readerFontSize;
    if (size < 28 || size > 80) size = 44;
    int spacing = g.cfg.readerLineSpacing;
    if (spacing < 100 || spacing > 200) spacing = 120;
    const int realSize = scaledReaderFontSize(size);
    const int lineHeight = (realSize * spacing + 50) / 100;  // spacing is a percentage
    const char *face = g.cfg.readerFontFace.empty() ? DEFAULTFONT : g.cfg.readerFontFace.c_str();
    ifont *font = OpenFontEx(face, realSize, lineHeight, 1);
    if (!font && face != DEFAULTFONT) font = OpenFontEx(DEFAULTFONT, realSize, lineHeight, 1);
    if (!font) font = OpenFont(face, realSize, 1);
    if (!font) font = OpenFont(DEFAULTFONT, realSize, 1);
    return font;
}

void onReaderFontTimer();  // declared before onReaderFontSelected uses it

// The system font dialog chosen in Settings: remember the family and reflow.
void onReaderFontSelected(char *fontr, char *fontb, char *fonti, char *fontbi) {
    (void)fontb;
    (void)fonti;
    (void)fontbi;
    if (!fontr) return;
    g.cfg.readerFontFace = fontr;  // an empty name means the built-in default
    g.cfg.save();
    appLog("reader font: " + std::string(fontr));
    // Reflow from a timer, not from the dialog callback: redrawing while the system
    // dialog is still closing is not safe on this firmware.
    SetWeakTimer("reader_font", onReaderFontTimer, 150);
}

// ---------------------------------------------------------------- primitives

// Raw (real-pixel) text: used by the reader, whose metrics are measured in pixels.
void textRaw(int x, int y, int w, int h, const std::string &s, ifont *font, int color,
             int flags) {
    if (!font || s.empty()) return;
    SetFont(font, color);
    DrawTextRect(x, y, w, h, const_cast<char *>(s.c_str()), flags);
}

// Scaled drawing primitives: coordinates are layout units, endpoints are scaled so
// adjacent rectangles never leave a one-pixel gap.
void fxRect(int x, int y, int w, int h, int color) {
    int x0 = px(x), y0 = px(y), x1 = px(x + w), y1 = px(y + h);
    DrawRect(x0, y0, x1 - x0, y1 - y0, color);
}

void fxFill(int x, int y, int w, int h, int color) {
    int x0 = px(x), y0 = px(y), x1 = px(x + w), y1 = px(y + h);
    FillArea(x0, y0, x1 - x0, y1 - y0, color);
}

void fxLine(int x0, int y0, int x1, int y1, int color) {
    DrawLine(px(x0), px(y0), px(x1), px(y1), color);
}

void fxStretch(int x, int y, int w, int h, const ibitmap *bmp, int flags) {
    int x0 = px(x), y0 = px(y), x1 = px(x + w), y1 = px(y + h);
    StretchBitmap(x0, y0, x1 - x0, y1 - y0, bmp, flags);
}

// Outline circle in layout units (the SDK only draws circles in real pixels).
void fxCircle(int cx, int cy, int r, int color) {
    int ccx = px(cx), ccy = px(cy);
    int rr = px(r);
    int thickness = px(4);
    if (thickness < 2) thickness = 2;
    if (rr <= thickness) rr = thickness + 2;
    for (int dy = -rr; dy <= rr; dy++) {
        int w = (int)sqrt((double)(rr * rr - dy * dy));
        FillArea(ccx - w, ccy + dy, thickness, 1, color);
        FillArea(ccx + w - thickness + 1, ccy + dy, thickness, 1, color);
    }
}

void addHit(int x, int y, int w, int h, int action) {
    Hit hit;
    hit.rect.x = x;
    hit.rect.y = y;
    hit.rect.w = w;
    hit.rect.h = h;
    hit.action = action;
    g.hits.push_back(hit);
}

int hitTest(int x, int y) {
    for (size_t i = 0; i < g.hits.size(); i++) {
        const irect &r = g.hits[i].rect;
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return g.hits[i].action;
    }
    return A_NONE;
}

void text(int x, int y, int w, int h, const std::string &s, ifont *font, int color, int flags) {
    int x0 = px(x), y0 = px(y), x1 = px(x + w), y1 = px(y + h);
    textRaw(x0, y0, x1 - x0, y1 - y0, s, font, color, flags);
}

// Round "!" button: opens the work's annotation.
void infoButton(int cx, int cy, int radius, int action) {
    fxCircle(cx, cy, radius, BLACK);
    text(cx - radius, cy - radius, 2 * radius, 2 * radius, "!", g.fontText, BLACK,
         ALIGN_CENTER | VALIGN_MIDDLE);
    addHit(cx - radius - 8, cy - radius - 8, 2 * radius + 16, 2 * radius + 16, action);
}

void button(int x, int y, int w, int h, const std::string &label, int action, bool filled,
            ifont *forcedFont = nullptr) {
    fxRect(x, y, w, h, BLACK);
    if (filled) fxFill(x + 3, y + 3, w - 6, h - 6, BLACK);
    ifont *font = forcedFont ? forcedFont : g.fontText;
    if (!forcedFont && font) {
        SetFont(font, BLACK);
        if (StringWidth(label.c_str()) > w - 24) font = g.fontSmall;
    }
    text(x + 12, y, w - 24, h, label, font, filled ? WHITE : BLACK,
         ALIGN_CENTER | VALIGN_MIDDLE);
    addHit(x, y, w, h, action);
}

// System-style strip on every screen: the clock on the left, a down arrow on the
// right that opens the PocketBook control panel (the "shade").
void drawStatusBar() {
    time_t now = time(nullptr);
    struct tm *tmNow = localtime(&now);
    char clock[16] = "--:--";
    if (tmNow) snprintf(clock, sizeof(clock), "%02d:%02d", tmNow->tm_hour, tmNow->tm_min);
    text(MARGIN, 0, 220, BAR_H, clock, g.fontSmall, DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);

    int cx = g.width - MARGIN - 40;
    int cy = BAR_H / 2 - 6;
    for (int i = 0; i < 13; i++) {
        fxLine(cx - 13 + i, cy + i, cx + 13 - i, cy + i, BLACK);
    }
    addHit(g.width - MARGIN - 100, 0, 140, BAR_H, A_SYSTEM_PANEL);
    addHit(0, 0, g.width, BAR_H, A_BAR);  // the rest of the strip is inert
    fxLine(0, BAR_H - 1, g.width, BAR_H - 1, LGRAY);
}

void header(const std::string &title, const std::string &right) {
    text(MARGIN, BAR_H + 8, g.width - 2 * MARGIN, 80, title, g.fontTitle, BLACK,
         ALIGN_LEFT | VALIGN_MIDDLE);
    if (!right.empty()) {
        text(MARGIN, BAR_H + 8, g.width - 2 * MARGIN, 80, right, g.fontSmall, DGRAY,
             ALIGN_RIGHT | VALIGN_MIDDLE);
    }
    fxLine(MARGIN, BAR_H + 96, g.width - MARGIN, BAR_H + 96, BLACK);
}

int footerTop() { return g.height - 130; }

void footerBack() {
    int w = 260;
    button(g.width - MARGIN - w, footerTop(), w, 100, "Назад", A_BACK, false);
}

// ---------------------------------------------------------------- busy views

// The reader turns Wi-Fi off for power saving, so every network action brings it
// up first. interactive=true shows the system connection UI when needed.
// realW x realH -> scale, layout units, fonts.
void applyScreenSize(int realW, int realH, bool reloadFonts) {
    if (realW <= 0 || realH <= 0) {
        realW = 1264;
        realH = 1680;
    }
    g.realW = realW;
    g.realH = realH;
    int base = realW < realH ? realW : realH;
    int scale = (base * 100 + 632) / 1264;  // rounded to the nearest percent
    if (scale < 45) scale = 45;
    if (scale > 140) scale = 140;
    g.uiScale = scale;
    g.width = realW * 100 / scale;
    g.height = realH * 100 / scale;
    if (reloadFonts) {
        g.fontTitle = openFontSafe(DEFAULTFONTB, scaledFontSize(54));
        g.fontBig = openFontSafe(DEFAULTFONTB, scaledFontSize(64));
        g.fontText = openFontSafe(DEFAULTFONT, scaledFontSize(40));
        g.fontSmall = openFontSafe(DEFAULTFONT, scaledFontSize(30));
        g.fontReader = openReaderFont();
        g.fontReaderBold = openReaderFontBold();
    }
}

bool ensureNetwork(bool interactive) {
    iv_netinfo *info = NetInfo();
    if (info && info->connected) {
        g.netWakeStarted = false;
        return true;
    }

    // Background work (home card sync, cover loading, the update check, progress
    // reporting) never blocks on the network: without Wi-Fi it is simply skipped and
    // the app keeps showing the data it already has. Connecting used to hang the UI
    // for a long time when no network was available.
    if (!interactive) return false;

    if (IsFlightModeEnabled()) {
        appDebug("network: flight mode is on");
        Message(ICON_WARNING, "Wi-Fi",
                "Включён режим полёта. Отключите его в настройках ридера и повторите.", 6000);
        return false;
    }

    // Wi-Fi sleeps after idle. Wake the radio and wait a little for the connection:
    // the setup dialog is only for the case when there is really no connection.
    appLog("network: offline (state " + std::to_string((int)GetNetState()) + ")");
    if (!g.netWakeTried) {
        g.netWakeTried = true;
        showBusy("Wi-Fi", "Подключаемся к сети…");
        int rc = NetConnectAsync(nullptr);
        appLog("network: wake -> NetConnectAsync " + std::to_string(rc));
        if (rc == NET_OK) {
            for (int i = 0; i < 80; i++) {  // up to ~12 s
                iv_usleep(150000);
                info = NetInfo();
                if (info && info->connected) break;
            }
        }
        info = NetInfo();
        if (info && info->connected) {
            g.netWakeTried = false;  // the next sleep will be woken again
            appLog(std::string("network: woken, connected to ") + (info->name[0] ? info->name : "Wi-Fi"));
            return true;
        }
        appLog("network: wake failed (state " + std::to_string((int)GetNetState()) + ")");
    }

    // Offer to set up the network once per run.
    if (!g.netSetupDeclined) {
        g.netSetupDeclined = true;
        int choice = DialogSynchro(ICON_QUESTION, "Wi-Fi",
                                   "Нет подключения к Wi-Fi.\nНастроить сеть?", "Настроить",
                                   "Отмена", nullptr);
        if (choice == 1) {
            // System network window: connects the saved network, or shows the list of
            // available ones (NetConnect(NULL) is the firmware's own network selector).
            appLog("network: system network window");
            int rc = NetConnect(nullptr);
            info = NetInfo();
            if (info && info->connected) {
                g.netWakeTried = false;
                appLog(std::string("network: connected to ") + (info->name[0] ? info->name : "Wi-Fi") +
                       " (NetConnect " + std::to_string(rc) + ")");
                return true;
            }
            appLog("network: still offline after the system window (" + std::to_string(rc) + ")");
        }
    }

    appLog("network: offline, working with saved data");
    Message(ICON_WARNING, "Нет сети",
            "Сайт author.today недоступен. Показаны последние сохранённые данные.", 6000);
    return false;
}

void showBusy(const std::string &title, const std::string &subtitle) {
    ClearScreen();
    text(0, g.height / 3, g.width, 100, title, g.fontBig, BLACK, ALIGN_CENTER | VALIGN_MIDDLE);
    text(MARGIN, g.height / 3 + 110, g.width - 2 * MARGIN, 90, subtitle, g.fontSmall, DGRAY,
         ALIGN_CENTER | VALIGN_MIDDLE);
    FullUpdate();

    const char *tag = "other";
    switch (g.screen) {
        case SC_READER: tag = "reader"; break;
        case SC_READER_MENU: tag = "menu"; break;
        case SC_READER_STATUS: tag = "status"; break;
        case SC_CHAPTERS: tag = "chapters"; break;
        case SC_INFO: tag = "info"; break;
        case SC_LIBRARY: tag = "library"; break;
        case SC_HOME: tag = "home"; break;
        default: break;
    }
    captureScreen(tag);
}

void updateProgress(int percent) {
    int barX = 90;
    int barW = g.width - 180;
    int barY = g.height / 3 + 240;
    int barH = 44;
    fxRect(barX, barY, barW, barH, BLACK);
    if (percent > 0) {
        int fill = (barW - 8) * percent / 100;
        if (fill > 0) fxFill(barX + 4, barY + 4, fill, barH - 8, BLACK);
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "%d%%", percent);
    text(0, barY + barH + 20, g.width, 70, buf, g.fontText, BLACK, ALIGN_CENTER | VALIGN_MIDDLE);
    PartialUpdate(0, px(barY - 10), g.realW, px(barH + 110));
}

// ---------------------------------------------------------------- network ops

void downloadWork(size_t index) {
    if (index >= g.works.size()) return;
    Work work = g.works[index];
    if (!ensureNetwork(true)) {
        refresh();
        return;
    }
    appLog("download start #" + work.id + " (" + g.cfg.format + ")");
    showBusy("Скачивание", work.title);
    ProgressFn progress = [](long long done, long long total) {
        int percent = total > 0 ? (int)(done * 100 / total) : 0;
        updateProgress(percent);
    };
    std::string path;
    std::string err;
    if (!g.ata.download(work, g.cfg.format, path, err, progress)) {
        appLog("download failed #" + work.id + ": " + err);
        bool onlineOnly = g.ata.lastDownloadNeedsOnline();
        refresh();
        if (onlineOnly && g.ata.hasCookies()) {
            // The author disabled downloading but the text is readable in the site's
            // reader - offer it right here instead of sending the reader to a browser.
            int choice = DialogSynchro(ICON_QUESTION, "Только онлайн", err.c_str(), "Читать здесь",
                                       "Позже", nullptr);
            if (choice == 1) openReader(work);
            return;
        }
        Message(ICON_ERROR, "Скачивание", err.c_str(), 9000);
        return;
    }
    appLog("download ok #" + work.id + " -> " + path);
    g.works[index].localPath = path;
    g.status = "Скачано: " + util::basenameOf(path);

    // Let the system index the new file, then offer to open it right away.
    BookPreparing(path.c_str());
    BookReady(path.c_str());
    AddLastOpen(path.c_str());
    refresh();
    int choice = DialogSynchro(ICON_QUESTION, "Готово", "Книга сохранена. Открыть сейчас?", "Открыть",
                               "Позже", nullptr);
    if (choice == 1) {
        Work opened = g.works[index];
        opened.localPath = path;
        if (index < g.works.size()) g.works[index].localPath = path;
        openLocalBook(opened);
    }
}

std::string shelfLabel(const std::string &state) {
    if (state == "all") return "Все книги";
    if (state == "downloaded") return "Скачанные";
    if (state == "finished") return "Прочитано";
    if (state == "saved") return "Отложено";
    if (state == "disliked") return "Не интересно";
    return "Читаю";
}

// Switches the library shelf: cached list first (instant), then the site.
// "Скачанные": a purely local shelf - every cached shelf is merged and filtered by the
// files that are really on the device. No network, works offline.
void loadDownloadedShelf() {
    static const char *states[] = {"all", "reading", "finished", "saved", "disliked"};
    std::vector<Work> merged;
    for (size_t s = 0; s < sizeof(states) / sizeof(states[0]); s++) {
        std::vector<Work> shelf;
        g.ata.loadCachedLibrary(shelf, states[s]);
        for (size_t i = 0; i < shelf.size(); i++) {
            bool seen = false;
            for (size_t k = 0; k < merged.size(); k++) {
                if (merged[k].id == shelf[i].id) {
                    seen = true;
                    break;
                }
            }
            if (!seen) merged.push_back(shelf[i]);
        }
    }
    g.ata.applyDownloadMarks(merged);
    std::vector<Work> only;
    for (size_t i = 0; i < merged.size(); i++) {
        if (merged[i].downloaded()) only.push_back(merged[i]);
    }
    std::stable_sort(only.begin(), only.end(), [](const Work &a, const Work &b) {
        return a.title < b.title;
    });
    g.works = only;
}

void switchShelf(const std::string &state) {
    if (g.libraryState == state) return;
    g.libraryState = state;
    g.cfg.libraryState = state;
    g.cfg.save();
    g.page = 0;
    if (state == "downloaded") {
        // Local shelf: files already on the device, no network at all.
        loadDownloadedShelf();
        ensureCoversForPage();
        g.screen = SC_LIBRARY;
        refresh();
        return;
    }
    std::vector<Work> cached;
    g.ata.loadCachedLibrary(cached, state);
    g.ata.applyDownloadMarks(cached);
    g.works = cached;
    g.screen = SC_LIBRARY;
    g.status = "Полка «" + shelfLabel(state) + "»: " + std::to_string((int)g.works.size()) + " " +
               util::pluralBooks((int)g.works.size());
    refresh();
    syncLibrary();
}

void syncLibrary() {
    if (g.libraryState == "downloaded") {
        loadDownloadedShelf();
        ensureCoversForPage();
        refresh();
        return;
    }
    if (!g.ata.hasCookies() && g.loginField.empty()) {
        Message(ICON_WARNING, "Вход", "Сначала войдите в аккаунт author.today", 5000);
        return;
    }
    if (!ensureNetwork(true)) {
        refresh();
        return;
    }
    showBusy("Библиотека", "Полка «" + shelfLabel(g.libraryState) + "»…");
    std::vector<Work> works;
    std::string err;
    bool ok = g.ata.fetchLibrary(works, err, true, g.libraryState);
    g.works = works;
    appLog(std::string("library[") + g.libraryState + "]: " + (ok ? "ok" : "fail") + ", " +
           std::to_string((int)works.size()) + " works" + (err.empty() ? "" : ", " + err));
    if (ok) {
        g.screen = SC_LIBRARY;
        g.page = 0;
        g.status = "Полка «" + shelfLabel(g.libraryState) + "»: " +
                   std::to_string((int)g.works.size()) + " " +
                   util::pluralBooks((int)g.works.size());
        ensureCoversForPage();
        refresh();
        // The site has just answered: refresh the home card from it as well.
        SetWeakTimer("home_sync", onHomeSyncTimer, 250);
        SetWeakTimer("update_check", onUpdateCheckTimer, 250);
        return;
    }
    if (!works.empty()) g.screen = SC_LIBRARY;
    refresh();
    Message(ICON_WARNING, "Библиотека", err.c_str(), 8000);
}

void doLogin() {
    if (g.loginField.empty()) {
        Message(ICON_WARNING, "Вход", "Введите логин (e-mail)", 4000);
        return;
    }
    if (g.passField.empty()) {
        Message(ICON_WARNING, "Вход", "Введите пароль", 4000);
        return;
    }
    if (!ensureNetwork(true)) {
        refresh();
        return;
    }
    showBusy("Вход", "Проверяем аккаунт…");
    std::string err;
    if (!g.ata.login(g.loginField, g.passField, g.codeField, err)) {
        appLog("login failed: " + err);
        refresh();
        Message(ICON_ERROR, "Вход", err.c_str(), 9000);
        return;
    }
    appLog("login ok");
    g.cfg.login = g.loginField;
    g.cfg.save();
    std::string name;
    g.ata.checkSession(name);
    g.userName = name;
    g.status = "Вход выполнен";
    g.screen = SC_LIBRARY;
    syncLibrary();
}

void addById(const std::string &rawId) {
    std::string id;
    for (size_t i = 0; i < rawId.size(); i++) {
        if (rawId[i] >= '0' && rawId[i] <= '9') id += rawId[i];
    }
    if (id.empty()) {
        Message(ICON_WARNING, "По номеру", "Нужен номер произведения (цифры из ссылки /work/…)", 6000);
        return;
    }
    if (!ensureNetwork(true)) {
        refresh();
        return;
    }
    showBusy("Поиск", "Запрашиваем произведение " + id + "…");
    Work work;
    std::string err;
    if (!g.ata.resolveWorkId(id, work, err)) {
        refresh();
        Message(ICON_ERROR, "Поиск", err.c_str(), 7000);
        return;
    }
    g.works.push_back(work);
    downloadWork(g.works.size() - 1);
}

// ---------------------------------------------------------------- online reader
//
// Works the author did not allow to download are read through the site's own
// reader: /reader/<workId> gives the chapter list, /reader/<workId>/chapter?id=
// gives the text (obfuscated, see reader.cpp). Everything below is UI + layout.

const int READER_TOP = 84;    // first text line (layout units): below the status strip
const int READER_FOOT = 70;   // bottom strip (layout units): chapter title + page counters

int readerTopPx() { return px(READER_TOP); }
int readerFootPx() { return px(READER_FOOT); }

int readerLineHeight() {
    if (!g.fontReader) return 53;
    int h = g.fontReader->linespacing;
    return h > 0 ? h : g.fontReader->height + 8;
}

// First-line indent of a paragraph (1.5 characters of the reader font).
int readerIndent() {
    if (!g.fontReader || g.fontReader->size <= 0) return 60;
    return g.fontReader->size * 3 / 2;
}

int readerLinesPerPage() {
    int available = (g.realH - readerFootPx()) - readerTopPx();
    int perPage = available / readerLineHeight();
    return perPage > 0 ? perPage : 1;
}

// Rows of the chapter list (same layout as the library list, but a lower row).
int tocRowsPerPage() { return ui::rowsPerPage(footerTop() - 130 - 176, 110); }

// Where we are inside the current chapter, percent (0..100). It is the share of the
// chapter's *characters* before the first line of the page: the phone lays the text out
// differently (font, margins, page size), so line/page counts do not match, while the
// text position does. The site's chapterProgress uses the same unit.
double readerChapterPercent() {
    if (g.rLines.empty() || g.rPages.empty()) return 0;
    size_t page = g.rPage < g.rPages.size() ? g.rPage : g.rPages.size() - 1;
    return reader::chapterPercentAtLine(g.rLines, g.rPages[page]);
}

// The page that contains the given chapter percent (the target text is on it).
size_t readerPageFromPercent(double percent) {
    if (g.rPages.size() <= 1) return 0;
    return reader::pageFromChapterPercent(g.rLines, g.rPages, percent);
}

// Percent where the current page ends (start of the next page; 100 on the last page).
// A position from another device inside this range is the same text, not "ahead".
double readerPageEndPercent() {
    if (g.rPages.empty()) return 100.0;
    size_t next = g.rPage + 1;
    if (next >= g.rPages.size()) return 100.0;
    return reader::chapterPercentAtLine(g.rLines, g.rPages[next]);
}

// Saves chapter + page + percent + page count. The page restores exactly when the
// layout did not change (same font, same orientation - checked by the page count);
// Book progress: chapters differ in length, so the position inside the book is the
// share of the text already read (the same number the site gets).
double readerWorkPercent() {
    if (g.rChapter >= g.rBook.chapters.size()) return 0;
    double total = 0;
    double before = 0;
    for (size_t i = 0; i < g.rBook.chapters.size(); i++) {
        double length = g.rBook.chapters[i].textLength > 0 ? (double)g.rBook.chapters[i].textLength
                                                           : 1.0;
        total += length;
        if (i < g.rChapter) before += length;
    }
    double current = g.rBook.chapters[g.rChapter].textLength > 0
                         ? (double)g.rBook.chapters[g.rChapter].textLength
                         : 1.0;
    double percent = total > 0 ? (before + current * readerChapterPercent() / 100.0) / total * 100.0
                               : 0.0;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    return percent;
}



// Tab-separated: id, chapterId, page, chapterPercent, totalPages, updatedAt,
// chapterIndex, chapterCount, bookPercent, chapterTitle, workTitle, author.
std::string positionField(const std::string &line, size_t index) {
    size_t start = 0;
    for (size_t i = 0; i < index; i++) {
        start = line.find('\t', start);
        if (start == std::string::npos) return "";
        start++;
    }
    size_t end = line.find('\t', start);
    return end == std::string::npos ? line.substr(start) : line.substr(start, end - start);
}

bool parsePositionLine(const std::string &line, std::string &workId, SavedPosition &saved) {
    if (line.empty()) return false;
    workId = positionField(line, 0);
    if (workId.empty()) return false;
    saved.chapterId = positionField(line, 1);
    saved.page = std::atoi(positionField(line, 2).c_str());
    std::string percent = positionField(line, 3);
    saved.percent = percent.empty() ? -1 : std::atof(percent.c_str());
    saved.totalPages = std::atoi(positionField(line, 4).c_str());
    saved.updatedAt = std::atoll(positionField(line, 5).c_str());
    saved.chapterIndex = std::atoi(positionField(line, 6).c_str());
    saved.chapterCount = std::atoi(positionField(line, 7).c_str());
    std::string book = positionField(line, 8);
    saved.bookPercent = book.empty() ? -1 : std::atof(book.c_str());
    saved.chapterTitle = positionField(line, 9);
    saved.workTitle = positionField(line, 10);
    saved.author = positionField(line, 11);
    return true;
}

// Tabs would break the format; titles do not contain them in practice.
std::string positionSafe(const std::string &value) {
    std::string out = value;
    for (size_t i = 0; i < out.size(); i++) {
        if (out[i] == '\t' || out[i] == '\n') out[i] = ' ';
    }
    return out;
}

// the percent survives everything else and is what the site knows.
// Writes one work's position into reading.tsv (replacing its old record). The
// timestamp is "now", so this record becomes the most recent one.
void saveReadingRecord(const std::string &workId, const SavedPosition &pos) {
    if (workId.empty()) return;
    std::string data;
    std::string existing;
    if (util::readFile(g.cfg.readingPath(), existing)) {
        std::vector<std::string> lines = util::splitLines(existing);
        for (size_t i = 0; i < lines.size(); i++) {
            size_t tab = lines[i].find('\t');
            if (tab == std::string::npos) continue;
            if (lines[i].substr(0, tab) == workId) continue;  // replaced below
            if (!lines[i].empty()) data += lines[i] + "\n";
        }
    }
    char chapterPercent[32];
    snprintf(chapterPercent, sizeof(chapterPercent), "%.2f", pos.percent);
    char bookPercent[32];
    snprintf(bookPercent, sizeof(bookPercent), "%.2f", pos.bookPercent);
    data += workId + "\t" + pos.chapterId + "\t" + std::to_string(pos.page) + "\t" +
            chapterPercent + "\t" + std::to_string(pos.totalPages) + "\t" +
            std::to_string((long long)time(nullptr)) + "\t" + std::to_string(pos.chapterIndex) + "\t" +
            std::to_string(pos.chapterCount) + "\t" + bookPercent + "\t" +
            positionSafe(pos.chapterTitle) + "\t" + positionSafe(pos.workTitle) + "\t" +
            positionSafe(pos.author) + "\n";
    util::writeFile(g.cfg.readingPath(), data);
}

void saveReadingPosition() {
    if (g.rBook.workId.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    g.homeSiteCardValid = false;  // reading here: the local position is the newest
    SavedPosition pos;
    pos.chapterId = g.rBook.chapters[g.rChapter].id;
    pos.page = g.rPage;
    pos.percent = readerChapterPercent();
    pos.totalPages = (int)g.rPages.size();
    pos.updatedAt = (long long)time(nullptr);
    pos.chapterIndex = (int)g.rChapter;
    pos.chapterCount = (int)g.rBook.chapters.size();
    pos.bookPercent = readerWorkPercent();
    pos.chapterTitle = g.rBook.chapters[g.rChapter].title;
    pos.workTitle = g.rBook.title;
    pos.author = g.rBook.author;
    saveReadingRecord(g.rBook.workId, pos);
}

bool loadReadingPosition(const std::string &workId, SavedPosition &saved) {
    std::string data;
    if (!util::readFile(g.cfg.readingPath(), data)) return false;
    std::vector<std::string> lines = util::splitLines(data);
    for (size_t i = 0; i < lines.size(); i++) {
        std::string id;
        SavedPosition parsed;
        if (!parsePositionLine(lines[i], id, parsed)) continue;
        if (id != workId) continue;
        saved = parsed;
        return true;
    }
    return false;
}

// The book read most recently (newest updatedAt) - shown on the home screen.
bool lastReadPosition(std::string &workId, SavedPosition &saved) {
    std::string data;
    if (!util::readFile(g.cfg.readingPath(), data)) return false;
    std::vector<std::string> lines = util::splitLines(data);
    long long newest = -1;
    for (size_t i = 0; i < lines.size(); i++) {
        std::string id;
        SavedPosition parsed;
        if (!parsePositionLine(lines[i], id, parsed)) continue;
        if (parsed.updatedAt < newest) continue;
        newest = parsed.updatedAt;
        workId = id;
        saved = parsed;
    }
    return newest >= 0 && !workId.empty();
}

// Wraps the chapter text for the current font/screen and splits it into pages.
void relayoutReader() {
    if (!g.fontReader) return;
    SetFont(g.fontReader, BLACK);
    reader::MeasureFn measure = [](const std::string &s) { return StringWidth(s.c_str()); };
    const int wrapWidth = px(g.width - 2 * MARGIN);
    g.rLines = reader::wrapText(g.rText, wrapWidth, readerIndent(), measure);

    // The chapter title belongs to the first page of the chapter, as a heading: it is
    // wrapped with the bold font and takes the same line height, so pagination stays
    // uniform and no separate "loading" screen is needed.
    if (g.rChapter < g.rBook.chapters.size() && g.fontReaderBold) {
        const std::string title = g.rBook.chapters[g.rChapter].title;
        if (!title.empty()) {
            SetFont(g.fontReaderBold, BLACK);
            std::vector<reader::TextLine> heading =
                reader::wrapText(title, wrapWidth, 0, measure);
            for (size_t i = 0; i < heading.size(); i++) {
                heading[i].heading = true;
                heading[i].paragraphStart = false;
            }
            reader::TextLine gapLine;
            gapLine.text = "";
            heading.push_back(gapLine);
            g.rLines.insert(g.rLines.begin(), heading.begin(), heading.end());
        }
    }
    g.rPages = reader::paginate(g.rLines, readerLinesPerPage());
    if (g.rPage >= g.rPages.size()) g.rPage = g.rPages.size() - 1;
    appDebug("reader layout: " + std::to_string(g.width) + "x" + std::to_string(g.height) +
           " lines/page=" + std::to_string(readerLinesPerPage()) +
           " bar_y=" + std::to_string(g.height - READER_FOOT));
}

// Tells the site where we are (best effort, no UI): the browser then continues from
// the same place. Only on chapter changes and when leaving the reader - a page turn
// must stay instant, so it never waits for the network.
// Percent of the *site* book when the local FB2 is read: the site's chapter lengths
// and the mapped chapter index are the only common ground.
double readerWorkPercentAgainst(const std::vector<ReaderChapter> &chapters, size_t index) {
    if (index >= chapters.size()) return 0;
    double total = 0;
    double before = 0;
    for (size_t i = 0; i < chapters.size(); i++) {
        double length = chapters[i].textLength > 0 ? (double)chapters[i].textLength : 1.0;
        total += length;
        if (i < index) before += length;
    }
    double current = chapters[index].textLength > 0 ? (double)chapters[index].textLength : 1.0;
    double percent = total > 0 ? (before + current * readerChapterPercent() / 100.0) / total * 100.0
                               : 0.0;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    return percent;
}

// Which chapter of the site's list the reader is in right now.
size_t currentSiteChapterIndex() {
    if (g.rLocal) {
        if (g.rSiteChapters.empty()) return 0;
        return reader::mapChapter(g.rBook.chapters, g.rChapter, g.rSiteChapters);
    }
    return g.rChapter;
}

// The other direction: which local FB2 chapter corresponds to the site's chapter.
size_t localChapterForSite(size_t siteIndex) {
    if (g.rBook.chapters.empty()) return 0;
    if (siteIndex >= g.rSiteChapters.size()) return g.rBook.chapters.size() - 1;
    const std::string &title = g.rSiteChapters[siteIndex].title;
    if (!title.empty()) {
        for (size_t i = 0; i < g.rBook.chapters.size(); i++) {
            if (g.rBook.chapters[i].title == title) return i;
        }
    }
    if (g.rSiteChapters.size() <= 1) return 0;
    double share = (double)siteIndex / (double)(g.rSiteChapters.size() - 1);
    size_t index = (size_t)(share * (double)(g.rBook.chapters.size() - 1) + 0.5);
    if (index >= g.rBook.chapters.size()) index = g.rBook.chapters.size() - 1;
    return index;
}

// author.today stores whatever it is told, even a step back, so only a position that is
// ahead of the site's is sent: opening a book or flipping back never rewinds the phone.
bool positionAheadOfSite() {
    if (!g.sitePositionKnown) return true;
    size_t here = currentSiteChapterIndex();
    if (here > g.siteChapterIndex) return true;
    if (here < g.siteChapterIndex) return false;
    return readerChapterPercent() > g.siteChapterPercent + 1.0;
}

void noteSitePosition(size_t chapter, double percent) {
    g.sitePositionKnown = true;
    g.siteChapterIndex = chapter;
    g.siteChapterPercent = percent;
}

// A downloaded FB2 has no site chapter ids: the chapters are mapped to the site's list
// (fetched in the background when the book was opened) so the phone sees the position.
void reportLocalReadingProgress() {
    if (g.rChapter >= g.rBook.chapters.size()) return;
    if (!ensureNetwork(false)) {
        requestProgressRetry();
        return;
    }
    if (g.rSiteChapters.empty()) {
        // The background link has not finished (or failed): try once here, so the first
        // page turn of an opened book still synchronises.
        appDebug("progress: local book not linked yet");
        if (g.ata.hasCookies()) onLinkLocalBookTimer();
        if (g.rSiteChapters.empty()) return;
    }
    if (!positionAheadOfSite()) return;
    size_t siteIndex = reader::mapChapter(g.rBook.chapters, g.rChapter, g.rSiteChapters);
    double chapterPercent = readerChapterPercent();
    double workPercent = readerWorkPercentAgainst(g.rSiteChapters, siteIndex);
    if (g.ata.reportReadingProgress(g.rBook, g.rSiteChapters[siteIndex].id, chapterPercent,
                                    workPercent)) {
        g.progressRetries = 0;
        noteSitePosition(siteIndex, chapterPercent);
        appLog("reader progress (local book) -> site: chapter " + std::to_string(siteIndex + 1) +
               "/" + std::to_string(g.rSiteChapters.size()) + ", book " +
               std::to_string((int)workPercent) + "%");
    } else {
        requestProgressRetry();
    }
}

void reportReadingProgress() {
    if (g.rLocal) {
        reportLocalReadingProgress();
        return;
    }
    if (g.rBook.sessionId.empty() || g.rChapter >= g.rBook.chapters.size()) return;
    if (!positionAheadOfSite()) return;
    if (!ensureNetwork(false)) {
        requestProgressRetry();
        return;
    }
    double chapterPercent = readerChapterPercent();
    double workPercent = readerWorkPercent();
    if (g.ata.reportReadingProgress(g.rBook, g.rBook.chapters[g.rChapter].id, chapterPercent,
                                    workPercent)) {
        g.progressRetries = 0;
        noteSitePosition(g.rChapter, chapterPercent);
        appDebug("reader: progress reported");
    } else {
        requestProgressRetry();
    }
}

// Wi-Fi sleeps after idle, so a report can fail with no network: wake it in the
// background and try again a few times (nothing blocks the reader).
void requestProgressRetry() {
    if (g.progressRetries >= 5) return;
    if (!wakeNetworkInBackground()) return;
    g.progressRetries++;
    appDebug("progress: wake/retry " + std::to_string(g.progressRetries) + " in 5 s");
    SetWeakTimer("progress_report", onProgressReportTimer, 5000);
}

void onProgressReportTimer() {
    ClearTimer(onProgressReportTimer);
    reportReadingProgress();
}

// Page turns report at most once every 30 seconds: the site gets the position while the
// book is still open, and a slow network never delays a page turn.
void maybeReportProgress() {
    time_t now = time(nullptr);
    if (g.lastProgressReport != 0 && now - g.lastProgressReport < 30) return;
    g.lastProgressReport = now;
    reportReadingProgress();
}

// Fetches (or takes from the disk cache) one chapter and lays it out. `chapterPercent`
// is the position inside the chapter (0..100), like the site's chapterProgress;
// `pageHint` is used only when the layout is unchanged (`pageHintTotal` matches).
bool loadReaderChapter(size_t index, double chapterPercent, int pageHint = -1,
                       int pageHintTotal = -1) {
    if (index >= g.rBook.chapters.size()) return false;
    const std::string title = g.rBook.chapters[index].title;

    // A downloaded FB2 lives in memory: no network, no cache, no prefetch.
    if (g.rLocal) {
        if (index >= g.rLocalTexts.size()) return false;
        g.rChapter = index;
        g.rText = g.rLocalTexts[index];
        g.rPage = 0;
        relayoutReader();
        g.rPage = readerPageFromPercent(chapterPercent);
        // The exact page is restored only when this device saved it with the same layout
        // (page count matches). A record saved from the site has no page hint.
        bool sameLayout = pageHintTotal > 0 && (size_t)pageHintTotal == g.rPages.size();
        if (pageHint >= 0 && sameLayout && (size_t)pageHint < g.rPages.size()) {
            g.rPage = (size_t)pageHint;
        }
        saveReadingPosition();
        return true;
    }

    // The reader turns Wi-Fi off' when it is idle, so a chapter that is not cached
    // yet needs the connection back before the request (cached ones do not).
    if (!g.ata.hasCachedChapter(g.rBook, g.rBook.chapters[index].id)) {
        if (!ensureNetwork(true)) {
            refresh();
            return false;
        }
    }

    // A cached chapter opens instantly: no full-screen "Глава N" flash, the title is
    // drawn as a heading on the first page instead.
    if (!g.ata.hasCachedChapter(g.rBook, g.rBook.chapters[index].id)) {
        showBusy("Глава", title.empty() ? ("№" + std::to_string(index + 1)) : title);
    }
    std::string text;
    std::string err;
    if (!g.ata.fetchReaderChapter(g.rBook, g.rBook.chapters[index].id, text, err)) {
        refresh();
        Message(ICON_ERROR, "Чтение", err.c_str(), 9000);
        return false;
    }
    g.rChapter = index;
    g.rText = text;
    g.rPage = 0;
    relayoutReader();
    g.rPage = readerPageFromPercent(chapterPercent);
    bool sameLayout = pageHintTotal > 0 && (size_t)pageHintTotal == g.rPages.size();
    if (pageHint >= 0 && sameLayout && (size_t)pageHint < g.rPages.size()) {
        g.rPage = (size_t)pageHint;
    }
    saveReadingPosition();

    // Warm the next chapter while the connection is still up: the reader puts Wi-Fi
    // to sleep after a while, and then "next chapter" is instant and offline.
    if (index + 1 < g.rBook.chapters.size() &&
        !g.ata.hasCachedChapter(g.rBook, g.rBook.chapters[index + 1].id)) {
        std::string nextText;
        std::string nextErr;
        if (g.ata.fetchReaderChapter(g.rBook, g.rBook.chapters[index + 1].id, nextText, nextErr)) {
            appDebug("prefetched chapter " + g.rBook.chapters[index + 1].id);
        } else {
            appDebug("prefetch failed: " + nextErr);
        }
    }
    return true;
}

// ------------------------------------------------------- reader typography

// Recreates the reader font and reflows the current chapter, keeping the place.
void applyReaderStyleChange() {
    g.cfg.save();
    // The old font is not closed: it may still be the current font of the canvas, and
    // font changes come from user taps, not from a loop, so the leak is negligible.
    g.fontReader = openReaderFont();
    g.fontReaderBold = openReaderFontBold();
    if (!g.rText.empty() && !g.rPages.empty()) {
        double percent = readerChapterPercent();
        relayoutReader();
        g.rPage = readerPageFromPercent(percent);
        saveReadingPosition();
    }
    refresh();
}

// Applied from a timer after the system font dialog closes.
void onReaderFontTimer() {
    ClearTimer(onReaderFontTimer);
    applyReaderStyleChange();
}

void adjustReaderFont(int delta) {
    int size = g.cfg.readerFontSize + delta;
    if (size < 28) size = 28;
    if (size > 80) size = 80;
    if (size == g.cfg.readerFontSize) return;
    g.cfg.readerFontSize = size;
    appDebug("font size: " + std::to_string(size) + " pt");
    applyReaderStyleChange();
}

void adjustReaderSpacing(int delta) {
    int spacing = g.cfg.readerLineSpacing + delta;
    if (spacing < 100) spacing = 100;
    if (spacing > 200) spacing = 200;
    if (spacing == g.cfg.readerLineSpacing) return;
    g.cfg.readerLineSpacing = spacing;
    appDebug("line spacing: " + std::to_string(spacing) + "%");
    applyReaderStyleChange();
}

// Downloaded book: the user chooses between the built-in reader and the stock one.
void openDownloadedBook(const Work &work) {
    int choice = DialogSynchro(ICON_QUESTION, work.title.empty() ? "Книга" : work.title.c_str(),
                               "Где открыть эту книгу?", "Наша читалка", "Читалка ридера",
                               nullptr);
    if (choice == 1) {
        openLocalBook(work);
    } else if (choice == 2) {
        AddLastOpen(work.localPath.c_str());
        OpenBook(work.localPath.c_str(), "", 0);
    }
}

// The site's chapter list for a local book: fetched after the first page is drawn, so
// opening a downloaded book stays instant. Also pushes the current position to the site.
void onLinkLocalBookTimer() {
    ClearTimer(onLinkLocalBookTimer);
    if (!g.rLocal || g.rBook.workId.empty()) return;
    if (!g.ata.hasCookies() || g.rSiteChapters.size() > 0) return;
    if (!ensureNetwork(false)) {
        requestProgressRetry();
        return;
    }
    ReaderBook site;
    std::string err;
    if (!g.ata.fetchReaderBook(g.rBook.workId, site, err)) {
        appDebug("progress link: " + err);
        return;
    }
    g.rSiteChapters = site.chapters;
    if (!site.sessionId.empty()) g.rBook.sessionId = site.sessionId;
    if (!site.userId.empty()) g.rBook.userId = site.userId;
    if (!site.startChapterId.empty()) {
        noteSitePosition(site.startIndex(), site.startProgress);
    }
    appLog("progress link: " + std::to_string(g.rSiteChapters.size()) + " site chapters");

    // The site may be ahead (read on a phone): offer the same jump as the online reader.
    size_t siteChapter = site.startIndex();
    bool siteHasPosition = !site.startChapterId.empty();
    bool siteAhead = siteHasPosition &&
                     (siteChapter > currentSiteChapterIndex() ||
                      (siteChapter == currentSiteChapterIndex() &&
                       site.startProgress > readerPageEndPercent() + 1.0));
    if (siteAhead) {
        char question[256];
        snprintf(question, sizeof(question),
                 "Вы читали на другом устройстве: глава %d из %d, %.0f%%.\n"
                 "Перейти на это место?",
                 (int)siteChapter + 1, (int)g.rSiteChapters.size(), site.startProgress);
        int choice = DialogSynchro(ICON_QUESTION, "Продолжить чтение", question, "Перейти",
                                   "Остаться", nullptr);
        if (choice == 1) {
            size_t localIndex = localChapterForSite(siteChapter);
            if (loadReaderChapter(localIndex, site.startProgress)) {
                g.screen = SC_READER;
                refresh();
                appLog("reader: jumped to the site position in the local book");
                return;
            }
        }
    }
    reportReadingProgress();  // our position goes to the site when it is ahead
}

// Downloaded FB2: the built-in reader works on the local file (chapters come from the
// FB2 sections). EPUB and damaged files fall back to the stock reader.
void openLocalBook(const Work &work) {
    const std::string &path = work.localPath;
    std::string lower = util::toLowerAscii(path);
    if (!util::endsWith(lower, ".fb2") && !util::endsWith(lower, ".fb2.zip") &&
        !util::endsWith(lower, ".zip")) {
        AddLastOpen(path.c_str());
        OpenBook(path.c_str(), "", 0);
        return;
    }
    std::string xml;
    std::string err;
    ReaderBook book;
    std::vector<std::string> texts;
    if (!fb2::readBookFile(path, xml, err) || !fb2::parseFb2(xml, book, texts, err)) {
        appLog("local fb2: " + err);
        Message(ICON_WARNING, "Чтение", ("Не удалось прочитать FB2 (" + err +
                                          ") — открываю штатной читалкой").c_str(), 6000);
        AddLastOpen(path.c_str());
        OpenBook(path.c_str(), "", 0);
        return;
    }
    book.workId = work.id;
    if (book.title.empty()) book.title = work.title;
    if (book.author.empty()) book.author = work.author;

    g.rLocal = true;
    g.rLocalTexts = texts;
    g.rSiteChapters.clear();
    g.sitePositionKnown = false;
    g.rBook = book;
    g.rText.clear();
    g.rLines.clear();
    g.rPages.clear();
    g.rPage = 0;
    g.tocPage = 0;

    size_t chapter = 0;
    double percent = 0;
    int pageHint = -1;
    int pageHintTotal = -1;
    SavedPosition saved;
    if (loadReadingPosition(work.id, saved)) {
        bool found = false;
        for (size_t i = 0; i < g.rBook.chapters.size(); i++) {
            if (g.rBook.chapters[i].id == saved.chapterId) {
                chapter = i;
                found = true;
                break;
            }
        }
        if (!found && !saved.chapterTitle.empty()) {
            // A record saved from the site (the home sync) carries the site's chapter id:
            // match the local chapter by its title.
            for (size_t i = 0; i < g.rBook.chapters.size(); i++) {
                if (g.rBook.chapters[i].title == saved.chapterTitle) {
                    chapter = i;
                    found = true;
                    break;
                }
            }
        }
        if (!found && saved.chapterCount > 0 && !g.rBook.chapters.empty()) {
            // Still unknown: map the site's chapter index proportionally.
            size_t from = saved.chapterIndex < 0 ? 0 : (size_t)saved.chapterIndex;
            double share = saved.chapterCount > 1
                               ? (double)from / (double)(saved.chapterCount - 1)
                               : 0.0;
            chapter = (size_t)(share * (double)(g.rBook.chapters.size() - 1) + 0.5);
            if (chapter >= g.rBook.chapters.size()) chapter = g.rBook.chapters.size() - 1;
        }
        percent = saved.percent >= 0 ? saved.percent : 0;
        pageHint = saved.page;
        pageHintTotal = saved.totalPages;
    }
    if (!loadReaderChapter(chapter, percent, pageHint, pageHintTotal)) return;
    g.screen = SC_READER;
    refresh();
    SetWeakTimer("reader_link", onLinkLocalBookTimer, 300);
}

void openReader(const Work &work) {
    g.rLocal = false;
    g.rLocalTexts.clear();
    if (!ensureNetwork(true)) {
        refresh();
        return;
    }
    showBusy("Онлайн-чтение", work.title.empty() ? work.id : work.title);
    ReaderBook book;
    std::string err;
    if (!g.ata.fetchReaderBook(work.id, book, err)) {
        refresh();
        Message(ICON_ERROR, "Онлайн-чтение", err.c_str(), 9000);
        return;
    }
    if (book.title.empty()) book.title = work.title;
    if (book.author.empty()) book.author = work.author;
    g.rBook = book;
    g.rText.clear();
    g.rLines.clear();
    g.rPages.clear();
    g.rPage = 0;
    g.tocPage = 0;

    // The site remembers the exact place (chapterId + chapterProgress); our own
    // reading.tsv is even more precise and wins when it has a real record — unless
    // the site points further, i.e. the book was read on another device.
    size_t serverChapter = g.rBook.startIndex();
    double serverPercent = g.rBook.startProgress;
    bool serverHasPosition =
        !g.rBook.startChapterId.empty() && (serverPercent > 1.0 || serverChapter > 0);
    g.sitePositionKnown = serverHasPosition;
    g.siteChapterIndex = serverChapter;
    g.siteChapterPercent = serverPercent;

    SavedPosition saved;
    bool localValid = false;
    size_t localChapter = 0;
    double localPercent = 0;
    int pageHint = -1;
    int pageHintTotal = -1;
    if (loadReadingPosition(work.id, saved)) {
        for (size_t i = 0; i < g.rBook.chapters.size(); i++) {
            if (g.rBook.chapters[i].id == saved.chapterId) {
                localChapter = i;
                localValid = true;
                break;
            }
        }
        if (localValid) {
            localPercent = saved.percent >= 0
                               ? saved.percent
                               : (saved.totalPages > 0
                                      ? 100.0 * saved.page / saved.totalPages
                                      : 0.0);
            pageHint = saved.page;
            pageHintTotal = saved.totalPages;
        }
    }

    size_t chapter = localValid ? localChapter : serverChapter;
    double percent = localValid ? localPercent : serverPercent;
    if (!localValid) {
        pageHint = -1;
        pageHintTotal = -1;
    }
    if (!loadReaderChapter(chapter, percent, pageHint, pageHintTotal)) return;

    // A position from another device inside the page we have just laid out is the same
    // text: the layouts differ, so line/page counts cannot be compared directly. Only a
    // position past the end of this page asks whether to jump.
    bool serverAhead = false;
    if (localValid && serverHasPosition) {
        if (serverChapter > chapter) {
            serverAhead = true;
        } else if (serverChapter == chapter) {
            serverAhead = serverPercent > readerPageEndPercent() + 1.0;
        }
    }
    if (serverAhead) {
        char question[256];
        snprintf(question, sizeof(question),
                 "Вы читали на другом устройстве: глава %d, %.0f%%.\n"
                 "Перейти на это место?",
                 (int)serverChapter + 1, serverPercent);
        int choice = DialogSynchro(ICON_QUESTION, "Продолжить чтение", question, "Перейти",
                                   "Остаться", nullptr);
        if (choice == 1) {
            appLog("reader: jumped to the position from another device");
            if (!loadReaderChapter(serverChapter, serverPercent)) return;
            chapter = serverChapter;
            percent = serverPercent;
        }
    }
    g.screen = SC_READER;
    refresh();

    // The site only knows what other devices told it: if our local position is further,
    // push it so the phone continues from here.
    if (serverHasPosition && !g.rLocal) {
        bool localAhead = chapter > serverChapter ||
                          (chapter == serverChapter && percent > serverPercent + 1.0);
        if (localAhead) {
            reportReadingProgress();
            appLog("reader: pushed the local position ahead of the site");
        }
    }
}

// ---------------------------------------------------------------- reading status

bool statusWasAsked(const std::string &workId) {
    std::string data;
    if (!util::readFile(g.cfg.statusAskedPath(), data)) return false;
    std::vector<std::string> lines = util::splitLines(data);
    for (size_t i = 0; i < lines.size(); i++) {
        if (util::trim(lines[i]) == workId) return true;
    }
    return false;
}

void markStatusAsked(const std::string &workId) {
    FILE *f = fopen(g.cfg.statusAskedPath().c_str(), "a");
    if (!f) return;
    fprintf(f, "%s\n", workId.c_str());
    fclose(f);
}

// At the end of the last chapter: offer to mark the work as read on the site.
void offerMarkFinished() {
    const std::string workId = g.rBook.workId;
    const char *lastChapter = "Это последняя глава книги";
    if (workId.empty() || statusWasAsked(workId)) {
        Message(ICON_INFORMATION, "Чтение", lastChapter, 4000);
        return;
    }
    int choice = DialogSynchro(ICON_QUESTION, "Книга дочитана",
                               "Поставить на author.today статус «Прочитано»?", "Прочитано",
                               "Позже", nullptr);
    markStatusAsked(workId);
    if (choice != 1) {
        Message(ICON_INFORMATION, "Чтение", lastChapter, 4000);
        return;
    }
    if (!ensureNetwork(true)) return;
    std::string err;
    if (!g.ata.updateLibraryState(workId, "finished", err)) {
        appLog("status update failed: " + err);
        Message(ICON_ERROR, "Статус", err.c_str(), 9000);
        return;
    }
    appLog("status: marked finished");

    // Reflect the change in the list we are showing: the work leaves the "reading"
    // shelf and belongs to "finished".
    updateLocalWorkState(workId, "finished");
    refresh();
    Message(ICON_INFORMATION, "Статус", "Книга отмечена как «Прочитано»", 4000);
}

// Keeps the visible library list in sync when a work changes its shelf.
void updateLocalWorkState(const std::string &workId, const std::string &state) {
    for (size_t i = 0; i < g.works.size(); i++) {
        if (g.works[i].id != workId) continue;
        g.works[i].state = state;
        if (g.libraryState != state) {
            g.works.erase(g.works.begin() + (long)i);
            g.page = ui::clampPage(g.page, ui::pageCount((int)g.works.size(), 1));
        }
        break;
    }
    g.ata.saveLibrary(g.works, g.libraryState);
}

// Reader menu -> "Статус книги" -> one of the four shelves.
void applyReaderStatus(const std::string &state) {
    const std::string workId = g.rBook.workId;
    if (workId.empty()) {
        Message(ICON_WARNING, "Статус", "Книга открыта не через сайт: статус менять нечему", 5000);
        return;
    }
    if (!ensureNetwork(true)) {
        refresh();
        return;
    }
    std::string err;
    if (!g.ata.updateLibraryState(workId, state, err)) {
        appLog("status change failed: " + err);
        Message(ICON_ERROR, "Статус", err.c_str(), 9000);
        return;
    }
    appLog("status: " + state);
    updateLocalWorkState(workId, state);
    g.screen = SC_READER;
    refresh();
    std::string text = "Статус изменён: " + shelfLabel(state);
    Message(ICON_INFORMATION, "Статус", text.c_str(), 4000);
}

void readerNextPage() {
    if (g.rPages.empty()) return;
    if (g.rPage + 1 < g.rPages.size()) {
        g.rPage++;
        saveReadingPosition();
        maybeReportProgress();
        refresh();
        return;
    }
    if (g.rChapter + 1 < g.rBook.chapters.size()) {
        reportReadingProgress();
        if (loadReaderChapter(g.rChapter + 1, 0)) {
            g.screen = SC_READER;
            maybeReportProgress();  // the new chapter is what the site should remember
            refresh();
        }
        return;
    }
    offerMarkFinished();
}

void readerPrevPage() {
    if (g.rPages.empty()) return;
    if (g.rPage > 0) {
        g.rPage--;
        saveReadingPosition();
        maybeReportProgress();
        refresh();
        return;
    }
    if (g.rChapter > 0) {
        reportReadingProgress();
        if (loadReaderChapter(g.rChapter - 1, 100)) {  // last page of that chapter
            g.screen = SC_READER;
            maybeReportProgress();
            refresh();
        }
        return;
    }
    Message(ICON_INFORMATION, "Чтение", "Это начало книги", 4000);
}

// ---------------------------------------------------------------- editors

void onEditDone(char *value) {
    if (value) {
        if (g.editTarget == 1) g.loginField = value;
        else if (g.editTarget == 2) g.passField = value;
        else if (g.editTarget == 3) g.codeField = value;
    }
    g.editTarget = 0;
    refresh();
}

void openEditor(const char *title, const std::string &initial, int flags, int target) {
    snprintf(g_editBuffer, sizeof(g_editBuffer), "%s", initial.c_str());
    g.editTarget = target;
    // OpenKeyboard is asynchronous: it returns while the keyboard is on screen.
    // Repainting here would immediately draw over it (and close it on the Era),
    // so the screen is refreshed from the keyboard callback instead.
    OpenKeyboard(title, g_editBuffer, sizeof(g_editBuffer) - 1, flags, onEditDone);
}

void onIdTyped(char *value) {
    std::string id = value ? value : "";
    g.editTarget = 0;
    refresh();
    if (!id.empty()) addById(id);
}

// ---------------------------------------------------------------- screens

// The home card: the book read most recently, resolved against the cached shelves so
// the cover and the file state come from the library.
bool buildLastWork(Work &work, SavedPosition &saved) {
    if (g.homeSiteCardValid) {
        work = g.homeSiteWork;
        saved = g.homeSiteSaved;
        return true;
    }
    std::string id;
    if (!lastReadPosition(id, saved)) return false;
    static const char *states[] = {"all", "reading", "finished", "saved", "disliked"};
    for (size_t s = 0; s < sizeof(states) / sizeof(states[0]); s++) {
        std::vector<Work> shelf;
        g.ata.loadCachedLibrary(shelf, states[s]);
        g.ata.applyDownloadMarks(shelf);
        for (size_t i = 0; i < shelf.size(); i++) {
            if (shelf[i].id == id) {
                work = shelf[i];
                return true;
            }
        }
    }
    if (saved.workTitle.empty()) return false;
    work.id = id;
    work.title = saved.workTitle;
    work.author = saved.author;
    return true;
}

// "Глава 4 из 11 · 27%" - only what is known.
std::string homeProgressLabel(const SavedPosition &saved) {
    std::string text;
    if (saved.chapterCount > 0) {
        text = "глава " + std::to_string(saved.chapterIndex + 1) + " из " +
               std::to_string(saved.chapterCount);
    }
    if (saved.bookPercent >= 0) {
        if (!text.empty()) text += "  ·  ";
        text += std::to_string((int)(saved.bookPercent + 0.5)) + "%";
    }
    return text;
}

// Reads the site's position for a work as a SavedPosition (chapter index/count, chapter
// percent, book percent). False when the site has no position for it.
bool fetchSitePosition(const std::string &workId, SavedPosition &sitePos) {
    ReaderBook site;
    std::string err;
    if (!g.ata.fetchReaderBook(workId, site, err)) return false;
    if (site.startChapterId.empty() || site.chapters.empty()) return false;
    size_t index = site.startIndex();
    if (index >= site.chapters.size()) index = site.chapters.size() - 1;
    // Chapter 1 at 0% means the site has no real reading position for this work.
    if (index == 0 && site.startProgress <= 1.0) return false;
    double chapterPercent = site.startProgress;
    if (chapterPercent < 0) chapterPercent = 0;
    if (chapterPercent > 100) chapterPercent = 100;

    double total = 0;
    double before = 0;
    for (size_t i = 0; i < site.chapters.size(); i++) {
        double length = site.chapters[i].textLength > 0 ? (double)site.chapters[i].textLength : 1.0;
        total += length;
        if (i < index) before += length;
    }
    double current = site.chapters[index].textLength > 0 ? (double)site.chapters[index].textLength
                                                         : 1.0;
    double bookPercent = total > 0 ? (before + current * chapterPercent / 100.0) / total * 100.0
                                   : 0.0;

    sitePos = SavedPosition();
    sitePos.chapterId = site.startChapterId;
    sitePos.chapterIndex = (int)index;
    sitePos.chapterCount = (int)site.chapters.size();
    sitePos.percent = chapterPercent;
    sitePos.bookPercent = bookPercent;
    sitePos.page = -1;  // no page hint: the site does not know our pages
    sitePos.chapterTitle = site.chapters[index].title;
    return true;
}

// The site is further than what this device remembers for that work.
bool siteAheadOfLocal(const std::string &workId, const SavedPosition &sitePos,
                      SavedPosition &local) {
    if (!loadReadingPosition(workId, local)) return true;  // never read here
    if (sitePos.chapterIndex > local.chapterIndex) return true;
    if (sitePos.chapterIndex < local.chapterIndex) return false;
    return sitePos.percent > local.percent + 8.0;
}

// Starts the Wi-Fi connection in the background without blocking the UI. Timers poll
// NetInfo() later; nothing is shown to the user.
bool wakeNetworkInBackground() {
    if (g.netWakeStarted) return true;
    g.netWakeStarted = true;
    int rc = NetConnectAsync(nullptr);
    appLog("network: background wake -> NetConnectAsync " + std::to_string(rc));
    if (rc != NET_OK) {
        g.netWakeStarted = false;
        return false;
    }
    return true;
}

// Another device may have moved to another book: ask the site for the "reading" shelf and
// take the first work whose site position is ahead of this device's. Runs in the
// background after the home screen is drawn; the connection is woken asynchronously and
// the timer retries, so the UI never blocks.
void syncHomeFromSite() {
    if (!g.ata.hasCookies()) return;
    if (!ensureNetwork(false)) {
        if (g.homeSyncRetries < 3 && wakeNetworkInBackground()) {
            g.homeSyncRetries++;
            SetWeakTimer("home_sync", onHomeSyncTimer, 4000);
        }
        return;
    }
    g.homeSyncRetries = 0;
    g.homeSyncAt = time(nullptr);

    std::vector<Work> shelf;
    std::string err;
    if (!g.ata.fetchLibrary(shelf, err, true, "reading")) {
        appDebug("home sync: shelf fetch failed: " + err);
        return;
    }
    // The card follows one book: the newest local record (read here, or saved by an
    // earlier sync). The sync only moves that book's position forward from the site, so
    // unread works sitting on the site's reading shelf never steal the card. Without any
    // record (fresh install) the first work of the shelf with a position becomes the card.
    std::string cardId;
    SavedPosition cardPos;
    bool hasCard = lastReadPosition(cardId, cardPos);

    int checked = 0;
    for (size_t i = 0; i < shelf.size() && checked < 3; i++) {
        if (hasCard && shelf[i].id != cardId) continue;
        SavedPosition sitePos;
        if (!fetchSitePosition(shelf[i].id, sitePos)) continue;
        checked++;
        if (hasCard) {
            SavedPosition local;
            if (!siteAheadOfLocal(shelf[i].id, sitePos, local)) continue;
        }

        sitePos.workTitle = shelf[i].title;
        sitePos.author = shelf[i].author;
        // Remember the site's position locally: the next start shows it on the card even
        // before (or without) a new sync, and the reader continues from it instead of
        // from the stale local record.
        saveReadingRecord(shelf[i].id, sitePos);
        g.homeSiteWork = shelf[i];
        g.homeSiteSaved = sitePos;
        g.homeSiteCardValid = true;
        appLog("home sync: #" + shelf[i].id + " ahead on the site (chapter " +
               std::to_string(sitePos.chapterIndex + 1) + "/" +
               std::to_string(sitePos.chapterCount) + ", " +
               std::to_string((int)sitePos.bookPercent) + "%)");
        if (g.screen == SC_HOME) refresh();
        return;
    }
    appDebug("home sync: nothing ahead on the site");
    if (g.homeSiteCardValid) {
        g.homeSiteCardValid = false;
        if (g.screen == SC_HOME) refresh();
    }
}

void onHomeSyncTimer() {
    ClearTimer(onHomeSyncTimer);
    // Allowed from the library too: the Wi-Fi usually comes up there, and by the time the
    // user returns home the card is already refreshed.
    if (g.screen != SC_HOME && g.screen != SC_LIBRARY) return;
    if (g.homeSyncAt != 0 && time(nullptr) - g.homeSyncAt < 45) return;
    syncHomeFromSite();
}

void drawContinueCard(int x, int y, int w, int h, const Work &work, const SavedPosition &saved) {
    fxRect(x, y, w, h, BLACK);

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
        fxStretch(x + 12, coverY, coverW, coverH, cover, 0);
    } else {
        fxRect(x + 12, coverY, coverW, coverH, LGRAY);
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
        fxRect(x + 12, barY, barW, barHeight, LGRAY);
        int fill = (int)(barW * saved.bookPercent / 100.0);
        if (fill > 0) fxFill(x + 12, barY, fill, barHeight, BLACK);
    }
    addHit(x, y, w, h, A_CONTINUE);
}

void drawHome() {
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
    // Card: cover + three text lines + the progress bar with bottom padding.
    int cardH = hasLast ? (compact ? 172 : 196) : 0;
    int cardGap = hasLast ? 24 : 0;
    (void)buttonsH;
    // Top-aligned: the logo sits just under the status bar, the rest follows.
    int y = BAR_H + 16;

    if (g.logo) {
        fxStretch((g.width - logoW) / 2, y, logoW, logoH, g.logo, 0);
    }
    y += logoH + 12;
    text(0, y, g.width, wordH, "author.today", g.fontBig, BLACK, ALIGN_CENTER | VALIGN_MIDDLE);
    y += wordH;
    text(0, y, g.width, subH, "для PocketBook · версия " + std::string(kVersion), g.fontSmall,
         DGRAY, ALIGN_CENTER | VALIGN_MIDDLE);
    y += subH + 18;
    fxLine(MARGIN, y, g.width - MARGIN, y, BLACK);
    y += 16 + gap;

    if (hasLast) {
        drawContinueCard(MARGIN, y, g.width - 2 * MARGIN, cardH, lastWork, lastSaved);
        y += cardH + cardGap;
    }

    int bw = g.width - 2 * MARGIN;
    button(MARGIN, y, bw, bh, "Моя библиотека", A_TO_LIBRARY, true);
    y += bh + gap;
    button(MARGIN, y, bw, bh, "Войти / сменить аккаунт", A_TO_LOGIN, false);
    y += bh + gap;
    button(MARGIN, y, bw, bh, "Настройки", A_TO_SETTINGS, false);
    y += bh + gap;
    button(MARGIN, y, bw, bh, "Выход", A_QUIT, false);
}
void drawLogin() {
    header("Вход в author.today", "");
    int y = 176;
    int rowH = 140;

    std::string loginShown = g.loginField.empty() ? "<нажмите, чтобы ввести>" : g.loginField;
    text(MARGIN, y, g.width - 2 * MARGIN, 50, "Логин (e-mail)", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    text(MARGIN, y + 55, g.width - 2 * MARGIN, 60, loginShown, g.fontText, BLACK,
         ALIGN_LEFT | VALIGN_MIDDLE);
    addHit(MARGIN, y, g.width - 2 * MARGIN, rowH, A_EDIT_LOGIN);
    y += rowH;
    fxLine(MARGIN, y, g.width - MARGIN, y, LGRAY);

    std::string passShown = g.passField.empty() ? "<нажмите, чтобы ввести>" : "********";
    text(MARGIN, y + 20, g.width - 2 * MARGIN, 50, "Пароль", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    text(MARGIN, y + 75, g.width - 2 * MARGIN, 60, passShown, g.fontText, BLACK,
         ALIGN_LEFT | VALIGN_MIDDLE);
    addHit(MARGIN, y, g.width - 2 * MARGIN, rowH, A_EDIT_PASS);
    y += rowH;
    fxLine(MARGIN, y, g.width - MARGIN, y, LGRAY);

    std::string codeShown = g.codeField.empty() ? "<если сайт просит код с почты>" : g.codeField;
    text(MARGIN, y + 20, g.width - 2 * MARGIN, 50, "Код подтверждения (необязательно)",
         g.fontSmall, DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
    text(MARGIN, y + 75, g.width - 2 * MARGIN, 60, codeShown, g.fontText, BLACK,
         ALIGN_LEFT | VALIGN_MIDDLE);
    addHit(MARGIN, y, g.width - 2 * MARGIN, rowH, A_EDIT_CODE);

    text(MARGIN, y + rowH + 10, g.width - 2 * MARGIN, 70,
         "Вход по e-mail и паролю. Аккаунт через VK ID: задайте пароль на сайте "
         "(или «забыли пароль»), затем войдите здесь.",
         g.fontSmall, DGRAY, ALIGN_LEFT | VALIGN_TOP);

    button(MARGIN, footerTop(), g.width - 2 * MARGIN - 300, 100, "Войти", A_DO_LOGIN, true);
    footerBack();
}

// The Era canvas is 4 bits per pixel; LoadBitmap alone does not decode JPG/PNG on
// this firmware, so the specific loaders are tried and the result is converted to the
// canvas depth. Debug logging tells which step worked on a given device.
ibitmap *loadImageScaled(const std::string &path, int w, int h) {
    ImageSignatureType type = GetImageType(path.c_str());
    icanvas *canvas = GetCanvas();
    const int canvasDepth = canvas ? canvas->depth : 8;
    ibitmap *image = nullptr;
    std::string how = "none";

    if (type == kImgTypePNG) {
        image = LoadPNGStretch(path.c_str(), w, h, 1, 0);
        how = "png-stretch";
    }
    if (!image) {
        // Generic decoder: 8-bit grayscale for any format, then match the canvas depth.
        ibitmap *grey = LoadImageToFormat(path.c_str(), kFmtGrayscale8);
        if (grey) {
            if (grey->depth > 4 && canvasDepth <= 4) {
                ibitmap *converted = CopyBitmapDepth8To4(grey);
                if (converted) grey = converted;
            }
            image = grey;
            how = "toformat";
        }
    }
    if (!image) {
        image = LoadBitmap(path.c_str());
        how = "bitmap";
    }
    if (!image) {
        appDebug("image failed: " + path + " (type " + std::to_string((int)type) + ")");
        return nullptr;
    }
    if (image->depth > 4 && canvasDepth <= 4) {
        ibitmap *converted = CopyBitmapDepth8To4(image);
        if (converted) image = converted;
    }
    appDebug("image ok: " + path + " via " + how + " " + std::to_string(image->width) + "x" +
             std::to_string(image->height) + " depth " + std::to_string(image->depth));
    return image;
}
// Cover of a work: decoded once and kept for the session (the SDK has no bitmap free).
ibitmap *coverBitmap(const std::string &id) {
    std::map<std::string, ibitmap *>::iterator it = g.covers.find(id);
    if (it != g.covers.end()) return it->second;
    const std::string path = g.cfg.coverPath(id);
    if (!util::fileExists(path)) return nullptr;
    ibitmap *image = loadImageScaled(path, 96, 128);
    if (!image) return nullptr;
    g.covers[id] = image;
    return image;
}

int libraryListTop() { return 290; }
int libraryColumns() { return g.gridMode ? 3 : 1; }
int libraryRowHeight() { return g.gridMode ? 384 : 210; }
int libraryRowsPerPage() {
    int wide = ui::rowsPerPage(footerTop() - libraryListTop(), libraryRowHeight());
    bool needNav = ui::pageCount((int)g.works.size(), wide * libraryColumns()) > 1;
    return ui::rowsPerPage(footerTop() - (needNav ? 130 : 0) - libraryListTop(),
                           libraryRowHeight());
}
int libraryPerPage() { return libraryRowsPerPage() * libraryColumns(); }

// Downloads covers for the works of the page the user is looking at (max 5 per call).
void ensureCoversForPage() {
    if (!g.ata.hasCookies()) return;
    if (!ensureNetwork(false)) return;  // silent: cached lists work offline
    int perPage = libraryPerPage();
    if (perPage <= 0) return;
    int first = ui::firstIndex(g.page, perPage);
    int last = first + perPage;
    if (last > (int)g.works.size()) last = (int)g.works.size();
    int fetched = 0;
    bool shownBusy = false;
    for (int i = first; i < last && fetched < 5; i++) {
        const Work &work = g.works[i];
        if (work.id.empty() || work.coverUrl.empty()) continue;
        if (util::fileExists(g.cfg.coverPath(work.id))) continue;
        if (!shownBusy) {
            showBusy("Обложки", "Загружаем обложки книг…");
            shownBusy = true;
        }
        std::string err;
        g.ata.fetchCover(work, err);
        fetched++;
    }
}

const WorkInfo &workInfoFor(const std::string &id) {
    std::map<std::string, WorkInfo>::iterator it = g.infoCache.find(id);
    if (it != g.infoCache.end()) return it->second;
    WorkInfo info;
    g.ata.loadCachedWorkInfo(id, info);
    return g.infoCache[id] = info;
}

int infoTextTop() { return 314; }  // title + cycle line + separator
int infoLineHeight() {
    if (!g.fontText) return 50;
    int h = g.fontText->linespacing;
    return h > 0 ? h : g.fontText->height + 8;
}

// Fetches work info for the visible page one work at a time (a short timer between
// requests, so the list stays usable and the cycle lines appear as they arrive).
void scheduleInfoFetch() {
    if (g.screen != SC_LIBRARY) return;
    SetWeakTimer("info_fetch", onInfoFetchTimer, 350);
}

void onInfoFetchTimer() {
    ClearTimer(onInfoFetchTimer);
    if (g.screen != SC_LIBRARY) return;
    if (!ensureNetwork(false)) return;
    int perPage = libraryPerPage();
    int first = ui::firstIndex(g.page, perPage);
    int last = first + perPage;
    if (last > (int)g.works.size()) last = (int)g.works.size();
    for (int i = first; i < last; i++) {
        const Work &w = g.works[i];
        WorkInfo cached;
        if (g.ata.loadCachedWorkInfo(w.id, cached)) continue;
        if (g.infoFailed.find(w.id) != g.infoFailed.end()) continue;
        std::string err;
        WorkInfo info;
        if (g.ata.fetchWorkInfo(w.id, info, err)) {
            g.infoCache.erase(w.id);
            appLog("info: #" + w.id + " " + AuthorToday::seriesLine(info));
            refresh();
        } else {
            g.infoFailed[w.id] = true;
            appDebug("info: #" + w.id + " failed: " + err);
            SetWeakTimer("info_fetch", onInfoFetchTimer, 350);
        }
        return;
    }
}

void openWorkInfo(size_t index) {
    if (index >= g.works.size()) return;
    const Work work = g.works[index];
    WorkInfo info;
    bool cached = g.ata.loadCachedWorkInfo(work.id, info);
    if (!cached || info.annotation.empty()) {
        if (!ensureNetwork(true)) return;
        showBusy("Аннотация", work.title.empty() ? work.id : work.title);
        std::string err;
        if (!g.ata.fetchWorkInfo(work.id, info, err)) {
            refresh();
            Message(ICON_WARNING, "Аннотация",
                    ("Не удалось загрузить аннотацию: " + err).c_str(), 6000);
            return;
        }
        g.infoCache.erase(work.id);
    }
    g.infoWork = work;
    g.infoSeries = AuthorToday::seriesLine(info);
    g.infoText = info.annotation;
    g.infoPage = 0;
    g.infoReturnScreen = (g.screen >= SC_HOME && g.screen <= SC_READER_STATUS) ? (int)g.screen
                                                                                : SC_LIBRARY;
    g.infoLines.clear();
    g.infoPages.clear();
    if (!g.infoText.empty() && g.fontText) {
        SetFont(g.fontText, BLACK);
        reader::MeasureFn measure = [](const std::string &s) { return StringWidth(s.c_str()); };
        g.infoLines = reader::wrapText(g.infoText, g.width - 2 * MARGIN, 0, measure);
    }
    int lineH = infoLineHeight();
    int top = infoTextTop();
    int fullH = footerTop() - top;
    int perPage = ui::rowsPerPage(fullH, lineH);
    int pages = ui::pageCount((int)g.infoLines.size(), perPage);
    if (pages > 1) {
        perPage = ui::rowsPerPage(fullH - 130, lineH);
    }
    g.infoPages = reader::paginate(g.infoLines, perPage);
    if (g.infoPages.empty()) g.infoPages.push_back(0);
    g.screen = SC_INFO;
    refresh();
}

void drawInfoScreen() {
    int pages = (int)g.infoPages.size();
    if (pages < 1) pages = 1;
    g.infoPage = (size_t)ui::clampPage((int)g.infoPage, pages);
    header("Аннотация", pages > 1 ? (std::to_string(g.infoPage + 1) + "/" + std::to_string(pages))
                                  : "");

    text(MARGIN, 176, g.width - 2 * MARGIN, 70, g.infoWork.title, g.fontText, BLACK,
         ALIGN_LEFT | VALIGN_MIDDLE);
    text(MARGIN, 246, g.width - 2 * MARGIN, 48, g.infoSeries, g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    fxLine(MARGIN, 308, g.width - MARGIN, 308, LGRAY);

    int lineH = infoLineHeight();
    int top = infoTextTop();
    if (g.infoLines.empty()) {
        text(MARGIN, top, g.width - 2 * MARGIN, 120, "Аннотация не указана.", g.fontText, DGRAY,
             ALIGN_LEFT | VALIGN_TOP);
    } else {
        size_t firstLine = g.infoPages[g.infoPage];
        size_t lastLine = (g.infoPage + 1 < g.infoPages.size()) ? g.infoPages[g.infoPage + 1]
                                                                 : g.infoLines.size();
        int lineNo = 0;
        for (size_t i = firstLine; i < lastLine && i < g.infoLines.size(); i++, lineNo++) {
            text(MARGIN, top + lineNo * lineH, g.width - 2 * MARGIN, lineH,
                 g.infoLines[i].text, g.fontText, BLACK, ALIGN_LEFT | VALIGN_TOP);
        }
    }

    int fy = footerTop();
    if (pages > 1) {
        int navY = fy - 130;
        int navW = (g.width - 2 * MARGIN - 20) / 2;
        button(MARGIN, navY, navW, 90, "Назад", A_INFO_PREV, false);
        button(MARGIN + navW + 20, navY, navW, 90, "Далее", A_INFO_NEXT, false);
    }
    button(MARGIN, fy, g.width - 2 * MARGIN, 100, "Закрыть", A_INFO_CLOSE, true);
}

void drawLibrary() {
    int filterTop = 176;
    int filterH = 90;
    int listTop = filterTop + filterH + 16;
    // The paging row is needed only when the list does not fit on one page; without it
    // the list gets the space back.
    int perPage = libraryPerPage();
    bool needNav = ui::pageCount((int)g.works.size(), perPage) > 1;
    int pages = ui::pageCount((int)g.works.size(), perPage);
    g.page = ui::clampPage(g.page, pages);

    std::string counter = std::to_string(g.page + 1) + "/" + std::to_string(pages);
    header("Моя библиотека", counter);

    // Shelf filters: the same four states the site's library has.
    struct ShelfButton {
        const char *state;
        const char *label;
        int action;
    };
    const ShelfButton shelves[] = {
        {"all", "Все", A_SHELF_ALL},
        {"reading", "Читаю", A_SHELF_READING},
        {"finished", "Прочитано", A_SHELF_FINISHED},
        {"saved", "Отложено", A_SHELF_SAVED},
        {"disliked", "Не интересно", A_SHELF_DISLIKED},
        {"downloaded", "Скачанные", A_SHELF_DOWNLOADED},
    };
    int count = (int)(sizeof(shelves) / sizeof(shelves[0]));
    int gap = 12;
    int shelfBw = (g.width - 2 * MARGIN - (count - 1) * gap) / count;
    for (int i = 0; i < count; i++) {
        bool active = g.libraryState == shelves[i].state;
        // One font for the whole row: short labels must not look bigger than long ones.
        button(MARGIN + i * (shelfBw + gap), filterTop, shelfBw, filterH, shelves[i].label,
               shelves[i].action, active, g.fontSmall);
    }

    if (g.works.empty()) {
        text(MARGIN, listTop + 120, g.width - 2 * MARGIN, 200,
             "На полке «" + shelfLabel(g.libraryState) +
                 "» пока нет книг. «Обновить» загрузит её с сайта.",
             g.fontText, DGRAY, ALIGN_CENTER | VALIGN_TOP);
    }

    // Two layouts over the same data: rows (cover, title, buttons) or a cover grid.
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
            fxRect(coverX, y, gridCoverW, gridCoverH, LGRAY);
            ibitmap *cover = coverBitmap(w.id);
            if (cover) {
                fxStretch(coverX + 1, y + 1, gridCoverW - 2, gridCoverH - 2, cover, 0);
            }
            text(x, y + gridCoverH + 4, cellW, 72, w.title, g.fontSmall, BLACK,
                 ALIGN_CENTER | VALIGN_TOP);
            const WorkInfo &wInfo = workInfoFor(w.id);
            text(x, y + gridCoverH + 76, cellW, 34, AuthorToday::seriesLine(wInfo), g.fontSmall,
                 DGRAY, ALIGN_CENTER | VALIGN_MIDDLE);
            // "!" in the top-right corner of the cell, next to the cover. Its hit is added
            // first so a tap on it opens the annotation rather than the book.
            const int infoR = 32;
            infoButton(x + cellW - infoR - 6, y + infoR + 6, infoR, A_INFO_BASE + index);
            addHit(coverX, y, gridCoverW, gridCoverH, A_WORK_BASE + index);
            // The cover, the title and the cycle open the book; the buttons stay buttons.
            addHit(x, y, cellW, gridCoverH + 108, A_WORK_BASE + index);
            const int buttonW = 170;
            int startX = x + (cellW - buttonW) / 2;
            int btnY = y + gridCoverH + 112;
            button(startX, btnY, buttonW, 56, w.downloaded() ? "Скачано" : "Скачать",
                   A_DOWNLOAD_BASE + index, false, g.fontSmall);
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
            fxRect(coverX, coverY, coverW, coverH, LGRAY);
            ibitmap *cover = coverBitmap(w.id);
            if (cover) {
                fxStretch(coverX + 1, coverY + 1, coverW - 2, coverH - 2, cover, 0);
            }
            int textX = coverX + coverW + 16;
            const int infoR = 38;
            int infoCx = buttonX - 24 - infoR;
            int infoCy = y + rowH / 2;
            int textW = (infoCx - infoR - 12) - textX;
            int ty = y + 8;
            text(textX, ty, textW, 62, w.title, g.fontText, BLACK, ALIGN_LEFT | VALIGN_MIDDLE);
            ty += 64;
            const WorkInfo &wInfo = workInfoFor(w.id);
            std::string cycle = AuthorToday::seriesLine(wInfo);
            if (!cycle.empty()) {
                text(textX, ty, textW, 42, cycle, g.fontSmall, DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
                ty += 44;
            }
            std::string sub = w.author.empty() ? ("#" + w.id) : (w.author + "  ·  #" + w.id);
            text(textX, ty, textW, 42, sub, g.fontSmall, DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
            ty += 44;
            if (w.downloaded()) {
                text(textX, ty, textW, 36, "есть в памяти ридера", g.fontSmall, DGRAY,
                     ALIGN_LEFT | VALIGN_MIDDLE);
            }
            // Cover and title open the book (with the reader choice when downloaded).
            addHit(MARGIN, y, infoCx - infoR - 8 - MARGIN, rowH, A_WORK_BASE + index);
            button(buttonX, y + (rowH - buttonH) / 2, buttonW, buttonH,
                   w.downloaded() ? "Скачано" : "Скачать", A_DOWNLOAD_BASE + index, false,
                   g.fontSmall);
            infoButton(infoCx, infoCy, infoR, A_INFO_BASE + index);
            fxLine(MARGIN, y + rowH, g.width - MARGIN, y + rowH, LGRAY);
            y += rowH;
        }
    }

    int fy = footerTop();
    int bw = (g.width - 2 * MARGIN - 2 * 16) / 3;
    button(MARGIN, fy, bw, 100, "Обновить", A_SYNC, true);
    button(MARGIN + bw + 16, fy, bw, 100, g.gridMode ? "Списком" : "Сеткой", A_TOGGLE_GRID,
           false);
    button(MARGIN + 2 * (bw + 16), fy, bw, 100, "Назад", A_BACK, false);

    // Row above the footer (only for a multi-page list):
    // "Предыдущая" | page numbers of one fixed size | "Следующая".
    if (needNav) {
        int navY = fy - 130;
        int stepW = 220;
        button(MARGIN, navY, stepW, 90, "Предыдущая", A_PAGE_PREV, false);
        button(g.width - MARGIN - stepW, navY, stepW, 90, "Следующая", A_PAGE_NEXT, false);

        int numbersX = MARGIN + stepW + 20;
        int numbersW = g.width - 2 * MARGIN - 2 * stepW - 40;
        int visible = pages < 5 ? pages : 5;
        int first = g.page - visible / 2;
        if (first < 0) first = 0;
        if (first > pages - visible) first = pages - visible;
        const int numberW = 110;
        const int numberGap = 8;
        int total = visible * numberW + (visible - 1) * numberGap;
        int startX = numbersX + (numbersW - total) / 2;
        for (int i = 0; i < visible; i++) {
            int number = first + i;  // zero-based
            std::string label = std::to_string(number + 1);
            button(startX + i * (numberW + numberGap), navY, numberW, 90, label,
                   A_PAGE_NUM_BASE + number, number == g.page, g.fontSmall);
        }
    }
}

void drawChapterList() {
    int listTop = 176;
    int perPage = tocRowsPerPage();
    int pages = ui::pageCount((int)g.rBook.chapters.size(), perPage);
    g.tocPage = ui::clampPage(g.tocPage, pages);

    header("Оглавление", std::to_string(g.tocPage + 1) + "/" + std::to_string(pages));

    int first = ui::firstIndex(g.tocPage, perPage);
    int y = listTop;
    int rowH = 110;
    for (int i = 0; i < perPage; i++) {
        int index = first + i;
        if (index >= (int)g.rBook.chapters.size()) break;
        const ReaderChapter &ch = g.rBook.chapters[index];
        bool current = (size_t)index == g.rChapter;
        if (current) fxFill(MARGIN, y + 4, g.width - 2 * MARGIN, rowH - 8, 0xEEEEEE);
        std::string label = std::to_string(index + 1) + ". " + ch.title;
        text(MARGIN + 10, y, g.width - 2 * MARGIN - 20, rowH, label, g.fontText, BLACK,
             ALIGN_LEFT | VALIGN_MIDDLE);
        addHit(MARGIN, y, g.width - 2 * MARGIN, rowH, A_TOC_BASE + index);
        fxLine(MARGIN, y + rowH, g.width - MARGIN, y + rowH, LGRAY);
        y += rowH;
    }

    int fy = footerTop();
    int navY = fy - 130;
    int navW = (g.width - 2 * MARGIN - 20) / 2;
    button(MARGIN, navY, navW, 90, "Назад", A_TOC_BACK, false);
    button(MARGIN + navW + 20, navY, navW, 90, "Далее", A_PAGE_NEXT, false);
    button(MARGIN, fy, g.width - 2 * MARGIN, 100, "К тексту", A_TOC_BACK, true);
}

// Draws one line of book text. Justified lines are stretched by widening the spaces
// so the right edge is even; the last line of a paragraph keeps natural spacing.
void drawBodyLine(int x, int y, int width, int lineH, const std::string &line, bool justify) {
    if (!g.fontReader || line.empty()) return;
    SetFont(g.fontReader, BLACK);
    if (!justify) {
        textRaw(x, y, width, lineH, line, g.fontReader, BLACK, ALIGN_LEFT | VALIGN_TOP);
        return;
    }

    std::vector<std::string> words;
    std::string word;
    for (size_t i = 0; i <= line.size(); i++) {
        if (i == line.size() || line[i] == ' ') {
            if (!word.empty()) {
                words.push_back(word);
                word.clear();
            }
        } else {
            word += line[i];
        }
    }
    if (words.size() < 2) {
        textRaw(x, y, width, lineH, line, g.fontReader, BLACK, ALIGN_LEFT | VALIGN_TOP);
        return;
    }

    int sum = 0;
    for (size_t i = 0; i < words.size(); i++) sum += StringWidth(words[i].c_str());
    int space = StringWidth(" ");
    int natural = sum + (int)(words.size() - 1) * space;
    int extra = width - natural;
    // Nothing to stretch (line already full) or the measurement is odd: leave as is.
    if (extra <= 0 || natural <= 0) {
        textRaw(x, y, width, lineH, line, g.fontReader, BLACK, ALIGN_LEFT | VALIGN_TOP);
        return;
    }

    int gap = space + extra / (int)(words.size() - 1);
    int cursor = x;
    for (size_t i = 0; i < words.size(); i++) {
        int wordWidth = StringWidth(words[i].c_str());
        textRaw(cursor, y, wordWidth + gap, lineH, words[i], g.fontReader, BLACK,
             ALIGN_LEFT | VALIGN_TOP);
        cursor += wordWidth + gap;
    }
}

void drawReader() {
    const std::string chapterTitle = g.rChapter < g.rBook.chapters.size()
                                         ? g.rBook.chapters[g.rChapter].title
                                         : std::string();
    const std::string pageLabel =
        g.rPages.empty()
            ? std::string()
            : ("стр. " + std::to_string(g.rPage + 1) + "/" + std::to_string(g.rPages.size()));
    const std::string chapterLabel = "гл. " + std::to_string(g.rChapter + 1) + "/" +
                                     std::to_string((int)g.rBook.chapters.size());


    // The body is drawn in real pixels: line heights and word widths come from the font.
    int lineH = readerLineHeight();
    int left = px(MARGIN);
    int width = px(g.width - 2 * MARGIN);
    int indent = readerIndent();
    size_t start = g.rPages.empty() ? 0 : g.rPages[g.rPage];
    int perPage = readerLinesPerPage();
    int y = readerTopPx();
    for (int i = 0; i < perPage; i++) {
        size_t index = start + (size_t)i;
        if (index >= g.rLines.size()) break;
        const reader::TextLine &line = g.rLines[index];
        if (line.heading) {
            textRaw(left, y, width, lineH, line.text, g.fontReaderBold, BLACK,
                    ALIGN_CENTER | VALIGN_TOP);
            y += lineH;
            continue;
        }
        int x = left + (line.paragraphStart ? indent : 0);
        int avail = width - (line.paragraphStart ? indent : 0);
        bool lastOfParagraph = (index + 1 >= g.rLines.size()) || g.rLines[index + 1].paragraphStart;
        drawBodyLine(x, y, avail, lineH, line.text, !lastOfParagraph);
        y += lineH;
    }

    // Bottom strip: chapter title on the left, "гл. N/M · стр. X/Y" on the right.
    int barTop = g.realH - readerFootPx();
    DrawLine(left, barTop, px(g.width - MARGIN), barTop, LGRAY);
    int rightWidth = px(320);
    int leftWidth = width - rightWidth - px(10);
    int stripY = barTop + px(6);
    int stripH = readerFootPx() - px(12);
    if (leftWidth > 0) {
        textRaw(left, stripY, leftWidth, stripH, chapterTitle, g.fontSmall, BLACK,
                ALIGN_LEFT | VALIGN_MIDDLE);
    }
    std::string right = chapterLabel;
    if (!pageLabel.empty()) right += "  ·  " + pageLabel;
    textRaw(left + width - rightWidth, stripY, rightWidth, stripH, right, g.fontSmall, DGRAY,
            ALIGN_RIGHT | VALIGN_MIDDLE);

    // Nine tap zones over the whole screen (3x3), no buttons:
    //   right column          -> next page
    //   centre column         -> reader menu
    //   left column, top      -> back to the library
    //   left column, middle+bottom -> previous page
    int cw = g.width / 3;
    int chh = (g.height - BAR_H) / 3;
    for (int row = 0; row < 3; row++) {
        addHit(2 * cw, BAR_H + row * chh, g.width - 2 * cw, chh, A_READ_NEXT);
        addHit(cw, BAR_H + row * chh, cw, chh, A_MENU);
    }
    addHit(0, BAR_H, cw, chh, A_READ_BACK);
    addHit(0, BAR_H + chh, cw, chh, A_READ_PREV);
    addHit(0, BAR_H + 2 * chh, cw, g.height - BAR_H - 2 * chh, A_READ_PREV);
}

std::string currentWorkState() {
    for (size_t i = 0; i < g.works.size(); i++) {
        if (g.works[i].id == g.rBook.workId) return g.works[i].state;
    }
    return "";
}

void drawReaderMenu() {
    header("Чтение", "");

    // Book card: the cover (when cached) and the title, like the library rows.
    int coverW = 120;
    int coverH = 160;
    int top = 176;
    ibitmap *cover = coverBitmap(g.rBook.workId);
    if (cover) {
        fxRect(MARGIN, top, coverW, coverH, LGRAY);
        fxStretch(MARGIN + 1, top + 1, coverW - 2, coverH - 2, cover, 0);
    }
    int titleX = cover ? (MARGIN + coverW + 20) : MARGIN;
    int titleW = g.width - MARGIN - titleX;
    text(titleX, top, titleW, 100, g.rBook.title, g.fontText, BLACK, ALIGN_LEFT | VALIGN_TOP);
    if (!g.rBook.author.empty()) {
        text(titleX, top + 110, titleW, 50, g.rBook.author, g.fontSmall, DGRAY,
             ALIGN_LEFT | VALIGN_MIDDLE);
    }
    top += coverH + 24;
    struct MenuItem {
        const char *label;
        int action;
    };
    const MenuItem items[] = {
        {"Продолжить чтение", A_MENU_RESUME},
        {"Оглавление", A_MENU_TOC},
        {"Статус книги", A_MENU_STATUS},
        {"Настройки шрифта", A_MENU_SETTINGS},
        {"В библиотеку", A_MENU_LIBRARY},
        {"Выход из приложения", A_MENU_EXIT_APP},
    };
    int y = top;
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        button(MARGIN, y, g.width - 2 * MARGIN, 120, items[i].label, items[i].action, false);
        y += 136;
    }
}

void drawReaderStatus() {
    header("Статус книги", "");
    if (!g.rBook.title.empty()) {
        text(MARGIN, 176, g.width - 2 * MARGIN, 56, g.rBook.title, g.fontSmall, DGRAY,
             ALIGN_LEFT | VALIGN_MIDDLE);
    }
    std::string current = currentWorkState();
    if (!current.empty()) {
        text(MARGIN, 240, g.width - 2 * MARGIN, 50, "сейчас: " + shelfLabel(current),
             g.fontSmall, DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
    }
    static const char *states[] = {"reading", "finished", "saved", "disliked"};
    static const char *labels[] = {"Читаю", "Прочитано", "Отложено", "Не интересно"};
    int y = 304;
    for (int i = 0; i < 4; i++) {
        button(MARGIN, y, g.width - 2 * MARGIN, 130, labels[i], A_STATUS_BASE + i,
               current == states[i]);
        y += 150;
    }
    button(MARGIN, y + 10, g.width - 2 * MARGIN, 110, "Назад", A_MENU_BACK, false);
}

// ---------------------------------------------------------------- OTA updates

std::string todayStamp() {
    time_t now = time(nullptr);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char buf[16];
    strftime(buf, sizeof(buf), "%Y-%m-%d", &tmv);
    return buf;
}

// The app lives in <root>/applications/author.today.app; the state dir is
// <root>/system/author.today, so the root is easy to derive.
std::string appsDir() {
    std::string root = g.cfg.home;
    const std::string tail = "/system/author.today";
    if (root.size() > tail.size() &&
        root.compare(root.size() - tail.size(), tail.size(), tail) == 0) {
        root = root.substr(0, root.size() - tail.size());
    }
    return root + "/applications";
}

void applyUpdate(const UpdateInfo &info) {
    const std::string dir = appsDir();
    const std::string appPath = dir + "/author.today.app";
    const std::string newPath = appPath + ".new";
    const std::string bakPath = appPath + ".bak";
    const std::string manifestUrl = update::manifestUrl();
    const std::string appUrl = update::resolveUrl(manifestUrl, info.url);
    const std::string sigUrl = update::resolveUrl(manifestUrl, info.sigUrl);
    util::makeDirs(dir);

    showBusy("Обновление", "Скачиваем версию " + info.version + "…");
    ProgressFn progress = [](long long done, long long total) {
        if (total > 0) updateProgress((int)(done * 100 / total));
    };
    HttpResult dl = g.updateHttp.download(appUrl, newPath, progress, 180);

    auto fail = [&](const std::string &reason) {
        std::remove(newPath.c_str());
        appLog("update failed: " + reason);
        refresh();
        Message(ICON_ERROR, "Обновление", ("Обновление не установлено: " + reason).c_str(), 9000);
    };
    if (!dl.ok()) {
        fail(dl.error.empty() ? ("HTTP " + std::to_string(dl.status)) : dl.error);
        return;
    }

    std::string data;
    if (!util::readFile(newPath, data) || data.empty()) {
        fail("файл не сохранился");
        return;
    }
    if (!update::looksLikeArmApp(data)) {
        fail("файл повреждён (не ARM-приложение)");
        return;
    }
    if (info.size > 0 && (long long)data.size() != info.size) {
        fail("размер файла не совпадает с манифестом");
        return;
    }
    if (update::sha256Hex(data) != info.sha256) {
        fail("контрольная сумма не совпадает");
        return;
    }

    showBusy("Обновление", "Проверяем подпись…");
    HttpResult sig = g.updateHttp.get(sigUrl, 25);
    if (!sig.ok()) {
        fail("подпись не скачалась");
        return;
    }
    if (!update::verifySignature(data, sig.body, update::kReleasePublicKeyPem)) {
        fail("подпись неверна");
        return;
    }

    // Keep the previous binary for a manual rollback, then swap atomically by rename.
    if (util::fileExists(appPath)) {
        std::string current;
        if (util::readFile(appPath, current)) util::writeFile(bakPath, current);
    }
    if (std::rename(newPath.c_str(), appPath.c_str()) != 0) {
        fail("не удалось заменить приложение");
        return;
    }
    appLog("update: installed " + info.version);
    refresh();
    Message(ICON_INFORMATION, "Обновление",
            ("Версия " + info.version + " установлена.\nЗакройте и откройте приложение.").c_str(),
            9000);
}

// interactive=true: from the Settings button (reports "no updates" and errors);
// interactive=false: the once-a-day check at start-up (silent when nothing is new).
// One attempt, no retry loops: bring Wi-Fi up (like the library sync does), ask for
// the manifest once and report the result. A transport failure (DNS not ready, no
// network) is not remembered as "checked today", so the next start or library sync
// tries again; the site's own answer (even an HTTP error) does count.
void runUpdateCheck(bool interactive) {
    // ensureNetwork has already shown the network dialog / the offline warning.
    if (!ensureNetwork(interactive)) return;
    if (interactive) showBusy("Обновление", "Проверяем обновления…");
    HttpResult res = g.updateHttp.get(update::manifestUrl(), 15);
    UpdateInfo info;
    std::string err;
    bool transportError = !res.ok() && !res.error.empty();
    if (!res.ok() || !update::parseManifest(res.body, info, err)) {
        std::string reason = res.ok() ? err
                                      : (res.error.empty() ? ("HTTP " + std::to_string(res.status))
                                                           : res.error);
        appLog("update: manifest failed: " + reason);
        if (!transportError) {
            g.cfg.lastUpdateCheck = todayStamp();
            g.cfg.save();
        }
        if (interactive) {
            refresh();
            Message(ICON_WARNING, "Обновление",
                    ("Не удалось проверить обновления: " + reason).c_str(), 7000);
        }
        return;
    }
    g.cfg.lastUpdateCheck = todayStamp();
    g.cfg.save();

    if (!update::versionNewer(info.version, kVersion)) {
        appDebug("update: up to date (" + std::string(kVersion) + ")");
        if (interactive) {
            refresh();
            Message(ICON_INFORMATION, "Обновление",
                    ("У вас последняя версия (" + std::string(kVersion) + ")").c_str(), 4000);
        }
        return;
    }
    refresh();
    std::string question =
        "Доступна версия " + info.version + " (у вас " + kVersion + ").";
    if (!info.notes.empty()) {
        // A long changelog does not fit the dialog: keep the first few lines.
        std::string notes = info.notes;
        if (notes.size() > 320) notes = notes.substr(0, 317) + "...";
        question += "\n\n" + notes;
    }
    int choice = DialogSynchro(ICON_QUESTION, "Обновление", question.c_str(), "Обновить", "Позже",
                               nullptr);
    if (choice == 1) applyUpdate(info);
}

void onUpdateCheckTimer() {
    ClearTimer(onUpdateCheckTimer);
    if (g.cfg.lastUpdateCheck == todayStamp()) return;
    if (!ensureNetwork(false)) {
        // Wi-Fi may be waking up in the background (home sync started it): look again
        // a little later instead of giving up until tomorrow.
        if (g.netWakeStarted && g.updateRetry < 4) {
            g.updateRetry++;
            SetWeakTimer("update_check", onUpdateCheckTimer, 4000);
        }
        return;
    }
    if (g.updateRetry > 0) {
        g.updateRetry = 0;
    }
    runUpdateCheck(false);
}

void checkUpdatesInteractive() {
    g.updateRetry = 0;
    runUpdateCheck(true);
}

void drawSettings() {
    header("Настройки", "");
    int y = 176;

    // Reader typography: the same controls serve the home menu and the reader menu.
    int stepperW = 140;
    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Шрифт чтения", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    y += 60;
    button(MARGIN, y, stepperW, 100, "-", A_FONT_MINUS, false);
    text(MARGIN + stepperW, y, g.width - 2 * MARGIN - 2 * stepperW, 100,
         std::to_string(g.cfg.readerFontSize) + " pt", g.fontText, BLACK,
         ALIGN_CENTER | VALIGN_MIDDLE);
    button(g.width - MARGIN - stepperW, y, stepperW, 100, "+", A_FONT_PLUS, false);
    y += 116;

    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Межстрочный интервал", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    y += 60;
    button(MARGIN, y, stepperW, 100, "-", A_LINE_MINUS, false);
    char spacing[16];
    snprintf(spacing, sizeof(spacing), "%.2f", g.cfg.readerLineSpacing / 100.0);
    text(MARGIN + stepperW, y, g.width - 2 * MARGIN - 2 * stepperW, 100, spacing, g.fontText,
         BLACK, ALIGN_CENTER | VALIGN_MIDDLE);
    button(g.width - MARGIN - stepperW, y, stepperW, 100, "+", A_LINE_PLUS, false);
    y += 116;

    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Шрифт", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    y += 60;
    std::string face = g.cfg.readerFontFace.empty() ? std::string("по умолчанию")
                                                    : g.cfg.readerFontFace;
    button(MARGIN, y, g.width - 2 * MARGIN, 100, "Шрифт: " + face, A_FONT_PICK, false);
    y += 116;

    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Формат скачивания", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    y += 60;
    bool fb2 = g.cfg.format == "fb2";
    button(MARGIN, y, 300, 100, "FB2", A_TOGGLE_FORMAT, fb2);
    button(MARGIN + 320, y, 300, 100, "EPUB", A_TOGGLE_FORMAT, !fb2);
    y += 116;

    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Обновления", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    y += 60;
    button(MARGIN, y, g.width - 2 * MARGIN, 100, "Проверить обновления (версия " + std::string(kVersion) + ")",
           A_CHECK_UPDATE, false);
    y += 116;

    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Папка для книг: " + g.cfg.books, g.fontSmall,
         DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
    y += 55;
    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Служебные файлы: " + g.cfg.home, g.fontSmall,
         DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
    y += 70;
    button(MARGIN, y, g.width - 2 * MARGIN, 100, "Выйти из аккаунта (сбросить cookies)", A_LOGOUT,
           false);
    y += 110;
    footerBack();
}

// Debug aid: when a "capture" file exists in the state dir, each screen render is
// dumped to screen-<name>.png so the layout on the device can be checked on a PC.
void captureScreen(const char *tag) {
    static time_t lastTime = 0;
    static std::string lastTag;
    if (!g.debug) return;  // release builds do not write screen dumps
    if (!util::fileExists(g.cfg.home + "/capture")) return;
    time_t now = time(nullptr);
    if (now == lastTime && lastTag == tag) return;
    lastTime = now;
    lastTag = tag;
    ibitmap *screen = BitmapFromScreen(0, 0, g.realW, g.realH);
    if (!screen) return;
    std::string path = g.cfg.home + "/screen-" + tag + ".png";
    SavePNG(path.c_str(), screen);
    appDebug("capture " + path + (util::fileExists(path) ? " ok" : " failed"));
}

void refresh() {
    if (!g.initialized) return;
    g.hits.clear();
    ClearScreen();
    drawStatusBar();
    switch (g.screen) {
        case SC_HOME: drawHome(); break;
        case SC_LOGIN: drawLogin(); break;
        case SC_LIBRARY: drawLibrary(); break;
        case SC_SETTINGS: drawSettings(); break;
        case SC_READER: drawReader(); break;
        case SC_CHAPTERS: drawChapterList(); break;
        case SC_READER_MENU: drawReaderMenu(); break;
        case SC_READER_STATUS: drawReaderStatus(); break;
        case SC_INFO: drawInfoScreen(); break;
    }
    FullUpdate();
    if (g.screen == SC_LIBRARY) scheduleInfoFetch();

    const char *tag = "other";
    switch (g.screen) {
        case SC_READER: tag = "reader"; break;
        case SC_READER_MENU: tag = "menu"; break;
        case SC_READER_STATUS: tag = "status"; break;
        case SC_CHAPTERS: tag = "chapters"; break;
        case SC_INFO: tag = "info"; break;
        case SC_LIBRARY: tag = "library"; break;
        case SC_HOME: tag = "home"; break;
        default: break;
    }
    captureScreen(tag);
}

// ---------------------------------------------------------------- events

void goLibrary() {
    // A cached list is still browsable without a session; the login prompt only makes
    // sense when there is nothing to show yet.
    if (g.works.empty() && !g.ata.hasCookies() && g.loginField.empty()) {
        g.status = "Сначала войдите в аккаунт";
        g.screen = SC_LOGIN;
        refresh();
        return;
    }
    // The library refreshes itself: the cached list is shown at once and then the site
    // is asked for the current one (there is no separate "refresh" button on home).
    g.screen = SC_LIBRARY;
    refresh();
    syncLibrary();
}

// The system control panel ("the shade") is opened by the firmware. Its symbol is
// looked up at run time: if a firmware lacks it, the app still starts and works.
void openSystemPanel() {
    typedef void (*OpenPanelFn)(control_panel *);
    static OpenPanelFn fn = (OpenPanelFn)dlsym(RTLD_DEFAULT, "OpenControlPanel");
    if (fn) {
        fn(nullptr);
        return;
    }
    appLog("system panel: OpenControlPanel is missing in this firmware");
    Message(ICON_INFORMATION, "Панель", "Прошивка не поддерживает системную панель", 3000);
}

void onTouch(int x, int y) {
    // Touches arrive in real pixels; the UI works in layout units.
    x = x * 100 / g.uiScale;
    y = y * 100 / g.uiScale;
    int action = hitTest(x, y);
    appDebug("touch " + std::to_string(x) + "," + std::to_string(y) + " -> " +
           std::to_string(action));
    if (action == A_NONE) {
        // A resumed app or a dialog can leave the hit map older than the visible screen
        // (the app is not restarted, only shown again). Repaint and retry once instead
        // of eating the tap: this is what used to make every button "dead" until a
        // redraw happened.
        refresh();
        action = hitTest(x, y);
        appDebug("retry -> " + std::to_string(action));
        if (action == A_NONE) return;
    }

    if (action >= A_INFO_BASE) {
        openWorkInfo((size_t)(action - A_INFO_BASE));
        return;
    }
    if (action >= A_DOWNLOAD_BASE) {
        size_t index = (size_t)(action - A_DOWNLOAD_BASE);
        if (index >= g.works.size()) return;
        if (g.works[index].downloaded()) {
            Message(ICON_INFORMATION, "Библиотека", "Книга уже скачана — нажмите «Читать»", 4000);
            return;
        }
        downloadWork(index);
        return;
    }

    if (action >= A_TOC_BASE) {
        size_t index = (size_t)(action - A_TOC_BASE);
        if (index >= g.rBook.chapters.size()) return;
        reportReadingProgress();  // leaving the current chapter
        if (!loadReaderChapter(index, 0)) return;
        g.screen = SC_READER;
        refresh();
        return;
    }

    if (action >= A_WORK_BASE) {
        size_t index = (size_t)(action - A_WORK_BASE);
        if (index >= g.works.size()) return;
        if (g.works[index].downloaded()) {
            openDownloadedBook(g.works[index]);
        } else {
            // "Читать" for a book that is not downloaded: the built-in online reader.
            openReader(g.works[index]);
        }
        return;
    }

    if (action >= A_PAGE_NUM_BASE && action < A_PAGE_NUM_BASE + 100) {
        g.page = action - A_PAGE_NUM_BASE;
        ensureCoversForPage();
        refresh();
        return;
    }

    if (action >= A_STATUS_BASE && action < A_STATUS_BASE + 4) {
        static const char *states[] = {"reading", "finished", "saved", "disliked"};
        applyReaderStatus(states[action - A_STATUS_BASE]);
        return;
    }

    switch (action) {
        case A_READ_PREV: readerPrevPage(); break;
        case A_READ_NEXT: readerNextPage(); break;
        case A_MENU:
            g.screen = SC_READER_MENU;
            refresh();
            break;
        case A_MENU_RESUME:
            g.screen = SC_READER;
            refresh();
            break;
        case A_MENU_TOC:
            g.tocPage = (int)(g.rChapter / (size_t)tocRowsPerPage());
            g.screen = SC_CHAPTERS;
            refresh();
            break;
        case A_MENU_STATUS:
            g.screen = SC_READER_STATUS;
            refresh();
            break;
        case A_MENU_LIBRARY:
            reportReadingProgress();
            g.screen = g.works.empty() ? SC_HOME : SC_LIBRARY;
            refresh();
            break;
        case A_MENU_BACK:
            g.screen = SC_READER_MENU;
            refresh();
            break;
        case A_MENU_SETTINGS:
            g.settingsFromReader = true;
            g.screen = SC_SETTINGS;
            refresh();
            break;
        case A_FONT_PICK:
            // An empty name means "the default font"; a null pointer crashes the
            // firmware's dialog.
            OpenFontSelector("Шрифт чтения", g.cfg.readerFontFace.c_str(), 0,
                             onReaderFontSelected);
            break;
        case A_FONT_MINUS: adjustReaderFont(-2); break;
        case A_FONT_PLUS: adjustReaderFont(2); break;
        case A_LINE_MINUS: adjustReaderSpacing(-5); break;
        case A_LINE_PLUS: adjustReaderSpacing(5); break;
        case A_SYSTEM_PANEL:
            appDebug("system panel: opened from the status bar");
            openSystemPanel();
            break;
        case A_BAR:
            break;  // inert part of the status strip
        case A_MENU_EXIT_APP:
            g.cfg.save();
            CloseApp();
            break;
        case A_INFO_CLOSE:
            g.screen = (g.infoReturnScreen >= SC_HOME && g.infoReturnScreen <= SC_READER_STATUS)
                           ? (Screen)g.infoReturnScreen
                           : SC_LIBRARY;
            refresh();
            break;
        case A_INFO_PREV:
            if (g.infoPage > 0) g.infoPage--;
            refresh();
            break;
        case A_INFO_NEXT:
            if (g.infoPage + 1 < g.infoPages.size()) g.infoPage++;
            refresh();
            break;
        case A_READ_TOC:
            g.tocPage = (int)(g.rChapter / (size_t)tocRowsPerPage());
            g.screen = SC_CHAPTERS;
            refresh();
            break;
        case A_TOC_BACK:
            g.screen = SC_READER;
            refresh();
            break;
        case A_READ_BACK:
            reportReadingProgress();  // leaving the reader
            g.screen = g.works.empty() ? SC_HOME : SC_LIBRARY;
            refresh();
            break;
        case A_TO_LOGIN: {
            // Bring Wi-Fi up while the user types, so "Войти" does not have to wait
            // for the connection dialog. Silent: no dialogs unless it really fails.
            bool online = ensureNetwork(false);
            g.status = online ? std::string("Wi-Fi подключён")
                              : std::string("Wi-Fi выключен — включится при входе");
            g.screen = SC_LOGIN;
            refresh();
            break;
        }
        case A_TO_LIBRARY: goLibrary(); break;
        case A_SYNC: syncLibrary(); break;
        case A_SHELF_ALL: switchShelf("all"); break;
        case A_SHELF_READING: switchShelf("reading"); break;
        case A_SHELF_FINISHED: switchShelf("finished"); break;
        case A_SHELF_SAVED: switchShelf("saved"); break;
        case A_SHELF_DISLIKED: switchShelf("disliked"); break;
        case A_SHELF_DOWNLOADED: switchShelf("downloaded"); break;
        case A_CHECK_UPDATE:
            checkUpdatesInteractive();
            return;
        case A_CONTINUE: {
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
        case A_TOGGLE_GRID:
            g.gridMode = !g.gridMode;
            g.cfg.libraryGrid = g.gridMode;
            g.cfg.save();
            g.page = 0;
            ensureCoversForPage();
            refresh();
            break;
        case A_TO_SETTINGS:
            g.settingsFromReader = false;
            g.screen = SC_SETTINGS;
            refresh();
            break;


        case A_QUIT: CloseApp(); break;
        case A_BACK:
            if (g.settingsFromReader && !g.rText.empty()) {
                g.settingsFromReader = false;
                g.screen = SC_READER;
                refresh();
                break;
            }
            // fall through
        case A_TO_HOME:
            g.settingsFromReader = false;
            g.screen = SC_HOME;
            refresh();
            SetWeakTimer("home_sync", onHomeSyncTimer, 300);
            break;
        case A_DO_LOGIN: doLogin(); break;
        case A_EDIT_LOGIN: openEditor("Логин (e-mail)", g.loginField, KBD_NORMAL, 1); break;
        case A_EDIT_PASS: openEditor("Пароль", g.passField, KBD_PASSWORD, 2); break;
        case A_EDIT_CODE: openEditor("Код с почты", g.codeField, KBD_NORMAL, 3); break;
        case A_PAGE_PREV:
            if (g.screen == SC_CHAPTERS) {
                if (g.tocPage > 0) g.tocPage--;
            } else if (g.page > 0) {
                g.page--;
                ensureCoversForPage();
            }
            refresh();
            break;
        case A_PAGE_NEXT:
            if (g.screen == SC_CHAPTERS) {
                g.tocPage++;
            } else {
                g.page++;
                ensureCoversForPage();
            }
            refresh();
            break;
        case A_ADD_BY_ID:
            g_editBuffer[0] = 0;
            g.editTarget = 4;
            OpenKeyboard("Номер произведения", g_editBuffer, sizeof(g_editBuffer) - 1, KBD_NUMERIC,
                         onIdTyped);
            break;
        case A_TOGGLE_FORMAT:
            g.cfg.format = (g.cfg.format == "fb2") ? "epub" : "fb2";
            g.cfg.save();
            refresh();
            break;

        case A_LOGOUT:
            g.ata.logout();
            g.userName.clear();
            g.status = "Вы вышли из аккаунта";
            refresh();
            Message(ICON_INFORMATION, "Выход",
                    "Cookies удалены. Войдите заново, чтобы скачивать книги.", 5000);
            break;
        default: break;
    }
}

int handler(int type, int par1, int par2) {
    switch (type) {
        case EVT_INIT:
            OpenScreen();
            {
                int sw = ScreenWidth();
                int sh = ScreenHeight();
                if (sw <= 0 || sh <= 0) {
                    sw = 1264;
                    sh = 1680;
                }
                applyScreenSize(sw, sh, false);
            }
            g.cfg.init(FLASHDIR);
            g.cfg.load();
            g.ata.setup(g.cfg);
            g.fontTitle = openFontSafe(DEFAULTFONTB, scaledFontSize(54));
            g.fontBig = openFontSafe(DEFAULTFONTB, scaledFontSize(64));
            g.fontText = openFontSafe(DEFAULTFONT, scaledFontSize(40));
            g.fontSmall = openFontSafe(DEFAULTFONT, scaledFontSize(30));
            g.fontReader = openReaderFont();
            g.fontReaderBold = openReaderFontBold();
            g.initialized = true;
            g.debug = getenv("AT_DEBUG") != nullptr || util::fileExists(g.cfg.home + "/debug");
            g.gridMode = g.cfg.libraryGrid;
            g.updateHttp.configure(g.cfg.cookiesPath(), "");
            SetWeakTimer("home_sync", onHomeSyncTimer, 1200);
            SetWeakTimer("update_check", onUpdateCheckTimer, 3000);
            {
                std::string logoPath = g.cfg.home + "/logo.png";
                if (!util::fileExists(logoPath)) {
                    logoPath = "/mnt/ext1/system/lib/author.today/logo.png";
                }
                if (util::fileExists(logoPath)) g.logo = loadImageScaled(logoPath, 320, 320);
                appDebug("logo: " + (g.logo ? logoPath : std::string("not found")));
            }
            g.loginField = g.cfg.login;
            if (!g.cfg.libraryState.empty()) g.libraryState = g.cfg.libraryState;
            appLog("start " + std::to_string(g.width) + "x" + std::to_string(g.height) + " home=" +
                   g.cfg.home + " books=" + g.cfg.books + " shelf=" + g.libraryState);
            appLog("screen: " + std::to_string(g.realW) + "x" + std::to_string(g.realH) +
                   " layout " + std::to_string(g.width) + "x" + std::to_string(g.height) +
                   " scale " + std::to_string(g.uiScale));

            // The firmware may show our canvas shifted by the status panel height (the
            // bottom rows then wrap to the top). We draw our own status strip, so ask
            // for an unshifted framebuffer - otherwise the chapter line lands on top.
            appDebug("panel: type=" + std::to_string(GetPanelType()) +
                   " height=" + std::to_string(PanelHeight()) +
                   " fb_offset=" + std::to_string(PanelHeightFBOffset()));
            SetPanelType(PANEL_ENABLED | PANEL_NO_FB_OFFSET);
            appDebug("panel after: type=" + std::to_string(GetPanelType()) +
                   " height=" + std::to_string(PanelHeight()) +
                   " fb_offset=" + std::to_string(PanelHeightFBOffset()));
            g.ata.loadCachedLibrary(g.works, g.libraryState);
            g.ata.applyDownloadMarks(g.works);
            if (!g.works.empty()) {
                g.status = "Список из кэша: " + std::to_string((int)g.works.size()) + " " +
                           util::pluralBooks((int)g.works.size()) +
                           ". Нажмите «Обновить с сайта», чтобы увидеть изменения.";
            } else {
                g.status = "Список пуст. Нажмите «Обновить с сайта», чтобы загрузить библиотеку.";
            }
            refresh();
            break;

        case EVT_NET_CONNECTED:
            appDebug("network: connected event");
            break;

        case EVT_NET_DISCONNECTED:
            appDebug("network: disconnected event");
            break;

        case EVT_SHOW:
            refresh();
            break;

        case EVT_FOREGROUND:
            // The reader resumes apps instead of restarting them; rebuild the screen
            // and the hit map so touches match what is on display.
            appDebug("foreground");
            refresh();
            break;

        case EVT_BACKGROUND:
            appDebug("background");
            if (g.screen == SC_READER || g.screen == SC_READER_MENU) {
                saveReadingPosition();
                reportReadingProgress();  // the app is going away: the site keeps the place
            }
            g.cfg.save();
            break;

        case EVT_ORIENTATION:
            {
                int sw = ScreenWidth();
                int sh = ScreenHeight();
                if (sw > 0 && sh > 0) applyScreenSize(sw, sh, true);
            }
            appDebug("orientation " + std::to_string(g.width) + "x" + std::to_string(g.height) +
                     " scale " + std::to_string(g.uiScale));
            // Re-flow the chapter for the new column width, keeping the place in the text.
            if (g.screen == SC_READER && !g.rLines.empty()) {
                double percent = readerChapterPercent();
                relayoutReader();
                g.rPage = readerPageFromPercent(percent);
            }
            refresh();
            break;

        case EVT_EXIT:
            if (g.screen == SC_READER || g.screen == SC_READER_MENU) {
                saveReadingPosition();
                reportReadingProgress();  // best effort: the site keeps the place
            }
            g.cfg.save();
            break;


        case EVT_POINTERUP: {
            int x = par1;
            int y = par2;
            // Some firmware packs the coordinates into par1 only.
            if (x > g.width || y > g.height || (par2 == 0 && par1 > g.width)) {
                x = par1 & 0xFFFF;
                y = (par1 >> 16) & 0xFFFF;
            }

            onTouch(x, y);
            break;
        }
        case EVT_KEYPRESS:
            appDebug("key 0x" + std::to_string(par1));
            if (par1 == IV_KEY_BACK || par1 == IV_KEY_HOME) {
                if (g.screen == SC_HOME) {
                    CloseApp();
                } else if (g.screen == SC_READER) {
                    reportReadingProgress();
                    g.screen = g.works.empty() ? SC_HOME : SC_LIBRARY;
                    refresh();
                } else if (g.screen == SC_CHAPTERS) {
                    g.screen = SC_READER;
                    refresh();
                } else if (g.screen == SC_READER_MENU) {
                    g.screen = SC_READER;
                    refresh();
                } else if (g.screen == SC_READER_STATUS) {
                    g.screen = SC_READER_MENU;
                    refresh();
                } else {
                    g.screen = SC_HOME;
                    refresh();
                }
            } else if (g.screen == SC_READER) {
                if (par1 == IV_KEY_PREV) readerPrevPage();
                else if (par1 == IV_KEY_NEXT) readerNextPage();
            } else if (par1 == IV_KEY_PREV) {
                if (g.page > 0) g.page--;
                refresh();
            } else if (par1 == IV_KEY_NEXT) {
                g.page++;
                refresh();
            }
            break;

        default: break;
    }
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    InkViewMain(handler);
    return 0;
}
