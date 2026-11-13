// Author.Today client for PocketBook (InkView application).
//
// The app logs into author.today, shows the user's library, downloads purchased
// books as FB2/EPUB into /mnt/ext1/Books/AuthorToday and hands them over to the
// built-in reader.

#include <inkview.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "ata.h"
#include "config.h"
#include "paging.h"
#include "util.h"

namespace {

enum Screen { SC_HOME, SC_LOGIN, SC_LIBRARY, SC_SETTINGS, SC_DIAG };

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
    A_TOGGLE_FORMAT,
    A_TOGGLE_TLS,
    A_TO_DIAG,
    A_NET_CHECK,
    A_LOGOUT,
    A_WORK_BASE = 1000
};

struct Hit {
    irect rect;
    int action;
};

struct AppState {
    Config cfg;
    AuthorToday ata;
    std::vector<Work> works;
    std::string userName;
    std::string status;
    std::string diagNet;
    std::string loginField;
    std::string passField;
    std::string codeField;
    Screen screen = SC_HOME;
    int page = 0;
    int editTarget = 0;
    int width = 0;
    int height = 0;
    bool initialized = false;
    std::vector<Hit> hits;
    ifont *fontTitle = nullptr;
    ifont *fontBig = nullptr;
    ifont *fontText = nullptr;
    ifont *fontSmall = nullptr;
};

AppState g;
char g_editBuffer[256];
const char *kVersion = "1.0";

const int MARGIN = 40;

void refresh();
void onIdTyped(char *value);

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

ifont *openFontSafe(const char *name, int size) {
    ifont *font = OpenFont(name, size, 1);
    if (!font) font = OpenFont(DEFAULTFONT, size, 1);
    return font;
}

// ---------------------------------------------------------------- primitives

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
    if (!font || s.empty()) return;
    SetFont(font, color);
    DrawTextRect(x, y, w, h, const_cast<char *>(s.c_str()), flags);
}

void button(int x, int y, int w, int h, const std::string &label, int action, bool filled) {
    DrawRect(x, y, w, h, BLACK);
    if (filled) FillArea(x + 3, y + 3, w - 6, h - 6, BLACK);
    text(x + 12, y, w - 24, h, label, g.fontText, filled ? WHITE : BLACK,
         ALIGN_CENTER | VALIGN_MIDDLE);
    addHit(x, y, w, h, action);
}

void header(const std::string &title, const std::string &right) {
    text(MARGIN, 24, g.width - 2 * MARGIN, 80, title, g.fontTitle, BLACK,
         ALIGN_LEFT | VALIGN_MIDDLE);
    if (!right.empty()) {
        text(MARGIN, 24, g.width - 2 * MARGIN, 80, right, g.fontSmall, DGRAY,
             ALIGN_RIGHT | VALIGN_MIDDLE);
    }
    DrawLine(MARGIN, 112, g.width - MARGIN, 112, BLACK);
}

int footerTop() { return g.height - 130; }

void footerBack() {
    int w = 260;
    button(g.width - MARGIN - w, footerTop(), w, 100, "Назад", A_BACK, false);
}

// ---------------------------------------------------------------- busy views

// The reader turns Wi-Fi off for power saving, so every network action brings it
// up first. interactive=true shows the system connection UI when needed.
bool ensureNetwork(bool interactive) {
    iv_netinfo *info = NetInfo();
    if (info && info->connected) return true;

    if (IsFlightModeEnabled()) {
        appLog("network: flight mode is on");
        if (interactive) {
            Message(ICON_WARNING, "Wi-Fi",
                    "Включён режим полёта. Отключите его в настройках ридера и повторите.", 6000);
        }
        return false;
    }

    appLog("network: connecting");
    if (interactive) {
        NetConnect2(nullptr, 1);  // system hourglass while connecting
    } else {
        NetConnectSilent(nullptr);
    }

    info = NetInfo();
    if (info && info->connected) {
        appLog(std::string("network: connected to ") + info->name);
        return true;
    }

    if (interactive) {
        // No saved network or the user cancelled: let the system ask.
        OpenNetworkInfo();
        Message(ICON_INFORMATION, "Wi-Fi",
                "Включите Wi-Fi и выберите сеть в системном окне, затем повторите действие.", 6000);
    }
    return false;
}

void showBusy(const std::string &title, const std::string &subtitle) {
    ClearScreen();
    text(0, g.height / 3, g.width, 100, title, g.fontBig, BLACK, ALIGN_CENTER | VALIGN_MIDDLE);
    text(MARGIN, g.height / 3 + 110, g.width - 2 * MARGIN, 90, subtitle, g.fontSmall, DGRAY,
         ALIGN_CENTER | VALIGN_MIDDLE);
    FullUpdate();
}

void updateProgress(int percent) {
    int barX = 90;
    int barW = g.width - 180;
    int barY = g.height / 3 + 240;
    int barH = 44;
    DrawRect(barX, barY, barW, barH, BLACK);
    if (percent > 0) {
        int fill = (barW - 8) * percent / 100;
        if (fill > 0) FillArea(barX + 4, barY + 4, fill, barH - 8, BLACK);
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "%d%%", percent);
    text(0, barY + barH + 20, g.width, 70, buf, g.fontText, BLACK, ALIGN_CENTER | VALIGN_MIDDLE);
    PartialUpdate(0, barY - 10, g.width, barH + 110);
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
        refresh();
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
    if (choice == 1) OpenBook(path.c_str(), "", 0);
}

void syncLibrary() {
    if (!g.ata.hasCookies() && g.loginField.empty()) {
        Message(ICON_WARNING, "Вход", "Сначала войдите в аккаунт author.today", 5000);
        return;
    }
    if (!ensureNetwork(true)) {
        refresh();
        return;
    }
    showBusy("Библиотека", "Загружаем список с сайта…");
    std::vector<Work> works;
    std::string err;
    bool ok = g.ata.fetchLibrary(works, err, true);
    g.works = works;
    appLog(std::string("library: ") + (ok ? "ok" : "fail") + ", " +
           std::to_string((int)works.size()) + " works" + (err.empty() ? "" : ", " + err));
    if (ok) {
        g.screen = SC_LIBRARY;
        g.page = 0;
        g.status = "Книг в библиотеке: " + std::to_string((int)g.works.size());
        refresh();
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

void drawHome() {
    header("Author.Today", "для PocketBook");
    bool compact = g.height < 1400;

    int y = compact ? 140 : 170;
    std::string account = g.userName.empty() ? std::string("аккаунт не проверен")
                                             : ("аккаунт: " + g.userName);
    std::string statusLine = g.ata.hasCookies() ? ("Вход сохранён · " + account)
                                                : std::string("Вход не выполнен");
    text(MARGIN, y, g.width - 2 * MARGIN, 55, statusLine, g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    y += compact ? 55 : 70;
    text(MARGIN, y, g.width - 2 * MARGIN, 55, g.status, g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);

    // The Era can be rotated; keep the button block inside the screen either way.
    y = compact ? 270 : 340;
    int bh = compact ? 95 : 130;
    int gap = compact ? 14 : 26;
    int bw = g.width - 2 * MARGIN;
    button(MARGIN, y, bw, bh, "Моя библиотека", A_TO_LIBRARY, true);
    y += bh + gap;
    button(MARGIN, y, bw, bh, "Войти / сменить аккаунт", A_TO_LOGIN, false);
    y += bh + gap;
    button(MARGIN, y, bw, bh, "Обновить с сайта", A_SYNC, false);
    y += bh + gap;
    button(MARGIN, y, bw, bh, "Настройки", A_TO_SETTINGS, false);
    y += bh + gap;
    button(MARGIN, y, bw, bh, "Диагностика", A_TO_DIAG, false);
    y += bh + gap;
    button(MARGIN, y, bw, bh, "Выход", A_QUIT, false);

    std::string hint = "версия " + std::string(kVersion) + " · формат " + g.cfg.format;
    text(MARGIN, footerTop() + 20, g.width - 2 * MARGIN, 60, hint, g.fontSmall, LGRAY,
         ALIGN_CENTER | VALIGN_MIDDLE);
}

void drawLogin() {
    header("Вход в author.today", "");
    int y = 170;
    int rowH = 140;

    std::string loginShown = g.loginField.empty() ? "<нажмите, чтобы ввести>" : g.loginField;
    text(MARGIN, y, g.width - 2 * MARGIN, 50, "Логин (e-mail)", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    text(MARGIN, y + 55, g.width - 2 * MARGIN, 60, loginShown, g.fontText, BLACK,
         ALIGN_LEFT | VALIGN_MIDDLE);
    addHit(MARGIN, y, g.width - 2 * MARGIN, rowH, A_EDIT_LOGIN);
    y += rowH;
    DrawLine(MARGIN, y, g.width - MARGIN, y, LGRAY);

    std::string passShown = g.passField.empty() ? "<нажмите, чтобы ввести>" : "********";
    text(MARGIN, y + 20, g.width - 2 * MARGIN, 50, "Пароль", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    text(MARGIN, y + 75, g.width - 2 * MARGIN, 60, passShown, g.fontText, BLACK,
         ALIGN_LEFT | VALIGN_MIDDLE);
    addHit(MARGIN, y, g.width - 2 * MARGIN, rowH, A_EDIT_PASS);
    y += rowH;
    DrawLine(MARGIN, y, g.width - MARGIN, y, LGRAY);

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

void drawLibrary() {
    int listTop = 140;
    int navHeight = 130;
    int perPage = ui::rowsPerPage(footerTop() - navHeight - listTop, 150);
    int pages = ui::pageCount((int)g.works.size(), perPage);
    g.page = ui::clampPage(g.page, pages);

    std::string counter = std::to_string(g.page + 1) + "/" + std::to_string(pages);
    header("Моя библиотека", counter);

    if (g.works.empty()) {
        text(MARGIN, 300, g.width - 2 * MARGIN, 160,
             "Список пуст. Нажмите «Обновить», чтобы загрузить библиотеку с сайта.", g.fontText,
             DGRAY, ALIGN_CENTER | VALIGN_MIDDLE);
    }

    int y = 140;
    int rowH = 150;
    int first = ui::firstIndex(g.page, perPage);
    for (int i = 0; i < perPage; i++) {
        int index = first + i;
        if (index >= (int)g.works.size()) break;
        const Work &w = g.works[index];
        if (w.downloaded()) FillArea(MARGIN, y + 6, g.width - 2 * MARGIN, rowH - 12, 0xEEEEEE);
        text(MARGIN + 10, y + 8, g.width - 2 * MARGIN - 40, 70, w.title, g.fontText, BLACK,
             ALIGN_LEFT | VALIGN_MIDDLE);
        std::string sub = w.author.empty() ? ("#" + w.id) : (w.author + "  ·  #" + w.id);
        text(MARGIN + 10, y + 78, g.width - 2 * MARGIN - 40, 55, sub, g.fontSmall, DGRAY,
             ALIGN_LEFT | VALIGN_MIDDLE);
        text(MARGIN + 10, y + 78, g.width - 2 * MARGIN - 20, 55,
             w.downloaded() ? "скачано" : "скачать", g.fontSmall,
             w.downloaded() ? DGRAY : BLACK, ALIGN_RIGHT | VALIGN_MIDDLE);
        addHit(MARGIN, y, g.width - 2 * MARGIN, rowH, A_WORK_BASE + index);
        DrawLine(MARGIN, y + rowH, g.width - MARGIN, y + rowH, LGRAY);
        y += rowH;
    }

    int fy = footerTop();
    int bw = (g.width - 2 * MARGIN - 40) / 3;
    button(MARGIN, fy, bw, 100, "Обновить", A_SYNC, true);
    button(MARGIN + bw + 20, fy, bw, 100, "По номеру", A_ADD_BY_ID, false);
    button(MARGIN + 2 * (bw + 20), fy, bw, 100, "Назад", A_BACK, false);

    int navY = fy - 130;
    int navW = (g.width - 2 * MARGIN - 20) / 2;
    button(MARGIN, navY, navW, 90, "◀ Предыдущая", A_PAGE_PREV, false);
    button(MARGIN + navW + 20, navY, navW, 90, "Следующая ▶", A_PAGE_NEXT, false);
}

void drawSettings() {
    header("Настройки", "");
    int y = 170;
    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Формат скачивания", g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_MIDDLE);
    y += 70;
    bool fb2 = g.cfg.format == "fb2";
    button(MARGIN, y, 300, 100, fb2 ? "FB2  ✓" : "FB2", A_TOGGLE_FORMAT, fb2);
    button(MARGIN + 320, y, 300, 100, fb2 ? "EPUB" : "EPUB  ✓", A_TOGGLE_FORMAT, !fb2);
    y += 150;

    text(MARGIN, y, g.width - 2 * MARGIN, 60, "TLS (нужно, если нет Wi-Fi с проверкой)", g.fontSmall,
         DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
    y += 60;
    button(MARGIN, y, g.width - 2 * MARGIN, 100,
           g.cfg.insecureTls ? "Непроверенный сертификат: включён" : "Непроверенный сертификат: выключен",
           A_TOGGLE_TLS, g.cfg.insecureTls);
    y += 130;

    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Папка для книг: " + g.cfg.books, g.fontSmall,
         DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
    y += 60;
    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Служебные файлы: " + g.cfg.home, g.fontSmall,
         DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
    y += 90;
    button(MARGIN, y, g.width - 2 * MARGIN, 110, "Выйти из аккаунта (сбросить cookies)", A_LOGOUT,
           false);
    y += 140;
    text(MARGIN, y, g.width - 2 * MARGIN, 200,
         "Скачиваются только книги, доступные вашему аккаунту. Приложение не обходит платный "
         "доступ и не хранит пароль: остаются только cookies сессии. Включайте непроверенный "
         "TLS только если без него не работает.",
         g.fontSmall, DGRAY, ALIGN_LEFT | VALIGN_TOP);
    footerBack();
}

void drawDiag() {
    header("Диагностика", std::string("v") + kVersion);
    int y = 150;
    int lh = 62;
    auto row = [&](const std::string &label, const std::string &value) {
        text(MARGIN, y, g.width - 2 * MARGIN, lh, label, g.fontSmall, DGRAY,
             ALIGN_LEFT | VALIGN_MIDDLE);
        text(MARGIN, y, g.width - 2 * MARGIN, lh, value, g.fontText, BLACK,
             ALIGN_RIGHT | VALIGN_MIDDLE);
        y += lh;
    };
    row("Экран", std::to_string(g.width) + " x " + std::to_string(g.height));
    row("Шрифты", (g.fontText && g.fontTitle) ? "загружены" : "не загрузились");
    row("Cookies сессии", g.ata.hasCookies() ? "есть" : "нет");
    row("TLS", g.cfg.insecureTls ? "без проверки" : "проверяется");
    row("Книг в списке", std::to_string((int)g.works.size()));
    y += 16;

    text(MARGIN, y, g.width - 2 * MARGIN, 60,
         "Сеть: " + (g.diagNet.empty() ? std::string("не проверялась") : g.diagNet), g.fontText,
         BLACK, ALIGN_LEFT | VALIGN_MIDDLE);
    y += 80;
    text(MARGIN, y, g.width - 2 * MARGIN, 80, "Лог: " + g.cfg.debugLogPath(), g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_TOP);
    y += 90;
    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Книги: " + g.cfg.books, g.fontSmall, DGRAY,
         ALIGN_LEFT | VALIGN_TOP);

    int fy = footerTop();
    int bw = (g.width - 2 * MARGIN - 20) / 2;
    button(MARGIN, fy, bw, 100, "Проверить сеть", A_NET_CHECK, true);
    button(MARGIN + bw + 20, fy, bw, 100, "Назад", A_BACK, false);
}

void refresh() {
    if (!g.initialized) return;
    g.hits.clear();
    ClearScreen();
    switch (g.screen) {
        case SC_HOME: drawHome(); break;
        case SC_LOGIN: drawLogin(); break;
        case SC_LIBRARY: drawLibrary(); break;
        case SC_SETTINGS: drawSettings(); break;
        case SC_DIAG: drawDiag(); break;
    }
    FullUpdate();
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
    if (g.works.empty()) {
        syncLibrary();
        return;
    }
    g.screen = SC_LIBRARY;
    refresh();
}

void onTouch(int x, int y) {
    int action = hitTest(x, y);
    appLog("touch " + std::to_string(x) + "," + std::to_string(y) + " -> " +
           std::to_string(action));
    if (action == A_NONE) return;

    if (action >= A_WORK_BASE) {
        size_t index = (size_t)(action - A_WORK_BASE);
        if (index >= g.works.size()) return;
        if (g.works[index].downloaded()) {
            AddLastOpen(g.works[index].localPath.c_str());
            OpenBook(g.works[index].localPath.c_str(), "", 0);
        } else {
            downloadWork(index);
        }
        return;
    }

    switch (action) {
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
        case A_TO_SETTINGS:
            g.screen = SC_SETTINGS;
            refresh();
            break;
        case A_TO_DIAG:
            g.screen = SC_DIAG;
            refresh();
            break;
        case A_NET_CHECK:
            if (!ensureNetwork(true)) {
                g.diagNet = "Wi-Fi не подключён";
                refresh();
                break;
            }
            showBusy("Сеть", "Проверяем author.today…");
            g.diagNet = g.ata.netCheck();
            appLog("netcheck: " + g.diagNet);
            refresh();
            break;
        case A_QUIT: CloseApp(); break;
        case A_BACK:
        case A_TO_HOME:
            g.screen = SC_HOME;
            refresh();
            break;
        case A_DO_LOGIN: doLogin(); break;
        case A_EDIT_LOGIN: openEditor("Логин (e-mail)", g.loginField, KBD_NORMAL, 1); break;
        case A_EDIT_PASS: openEditor("Пароль", g.passField, KBD_PASSWORD, 2); break;
        case A_EDIT_CODE: openEditor("Код с почты", g.codeField, KBD_NORMAL, 3); break;
        case A_PAGE_PREV:
            if (g.page > 0) g.page--;
            refresh();
            break;
        case A_PAGE_NEXT:
            g.page++;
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
        case A_TOGGLE_TLS:
            g.cfg.insecureTls = !g.cfg.insecureTls;
            g.cfg.save();
            g.ata.setup(g.cfg);
            appLog(std::string("insecure tls: ") + (g.cfg.insecureTls ? "on" : "off"));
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
            g.width = ScreenWidth();
            g.height = ScreenHeight();
            // Era is 1264x1680: a sane fallback keeps the layout usable even if the
            // framework reports zeroes before the first paint.
            if (g.width <= 0 || g.height <= 0) {
                g.width = 1264;
                g.height = 1680;
            }
            g.cfg.init(FLASHDIR);
            g.cfg.load();
            g.ata.setup(g.cfg);
            g.fontTitle = openFontSafe(DEFAULTFONTB, 54);
            g.fontBig = openFontSafe(DEFAULTFONTB, 64);
            g.fontText = openFontSafe(DEFAULTFONT, 40);
            g.fontSmall = openFontSafe(DEFAULTFONT, 30);
            g.initialized = true;
            g.loginField = g.cfg.login;
            appLog("start " + std::to_string(g.width) + "x" + std::to_string(g.height) + " home=" +
                   g.cfg.home + " books=" + g.cfg.books);
            g.ata.loadCachedLibrary(g.works);
            g.ata.applyDownloadMarks(g.works);
            if (!g.works.empty()) {
                g.status = "Список из кэша: " + std::to_string((int)g.works.size()) + " книг";
            } else {
                g.status = "Нажмите «Моя библиотека», чтобы загрузить список";
            }
            refresh();
            break;

        case EVT_NET_CONNECTED:
            appLog("network: connected event");
            break;

        case EVT_NET_DISCONNECTED:
            appLog("network: disconnected event");
            break;

        case EVT_SHOW:
            refresh();
            break;

        case EVT_ORIENTATION:
            g.width = ScreenWidth();
            g.height = ScreenHeight();
            appLog("orientation " + std::to_string(g.width) + "x" + std::to_string(g.height));
            refresh();
            break;

        case EVT_EXIT:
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
            appLog("key 0x" + std::to_string(par1));
            if (par1 == IV_KEY_BACK || par1 == IV_KEY_HOME) {
                if (g.screen == SC_HOME) {
                    CloseApp();
                } else {
                    g.screen = SC_HOME;
                    refresh();
                }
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
