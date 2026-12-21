#!/usr/bin/env python3
"""In-app OTA: manifest check, download, SHA-256 + signature, replace the .app."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

# ---- includes
if '#include "update.h"' not in text:
    text = text.replace('#include "util.h"', '#include "util.h"\n#include "http.h"\n'
                        '#ifdef AT_PUBKEY_HEADER\n#include AT_PUBKEY_HEADER\n#else\n'
                        '#include "release_key.h"\n#endif\n#include "update.h"')

# ---- version bump
text = text.replace('const char *kVersion = "1.2";', 'const char *kVersion = "1.2";')
text = text.replace('const char *kVersion = "1.1";', 'const char *kVersion = "1.2";')

# ---- state
old = '''    bool homeSiteCardValid = false;
'''
new = '''    Http updateHttp;                  // GitHub requests (updates), separate cookie handle
    bool homeSiteCardValid = false;
'''
if old not in text:
    raise SystemExit("state anchor not found")
text = text.replace(old, new, 1)

# ---- action enum
if "A_CHECK_UPDATE" not in text:
    text = text.replace("    A_CONTINUE,", "    A_CONTINUE,\n    A_CHECK_UPDATE,")

# ---- forward declarations
old = '''void onLinkLocalBookTimer();
void onHomeSyncTimer();'''
new = '''void onLinkLocalBookTimer();
void onHomeSyncTimer();
void onUpdateCheckTimer();'''
if old not in text:
    raise SystemExit("forward decls not found")
text = text.replace(old, new)

# ---- update functions, placed before drawSettings
anchor = 'void drawSettings() {'
add = '''// ---------------------------------------------------------------- OTA updates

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
            ("Версия " + info.version + " установлена.\\nЗакройте и откройте приложение.").c_str(),
            9000);
}

// interactive=true: from the Settings button (reports "no updates" and errors);
// interactive=false: the once-a-day check at start-up (silent when nothing is new).
void runUpdateCheck(bool interactive) {
    bool network = interactive ? ensureNetwork(true) : ensureNetwork(false);
    if (!network) {
        if (interactive) Message(ICON_WARNING, "Обновление", "Нет подключения к сети", 4000);
        return;
    }
    if (interactive) showBusy("Обновление", "Проверяем обновления…");
    HttpResult res = g.updateHttp.get(update::manifestUrl(), 25);
    g.cfg.lastUpdateCheck = todayStamp();  // checked today either way
    g.cfg.save();

    UpdateInfo info;
    std::string err;
    if (!res.ok() || !update::parseManifest(res.body, info, err)) {
        std::string reason = res.ok() ? err
                                      : (res.error.empty() ? ("HTTP " + std::to_string(res.status))
                                                           : res.error);
        appDebug("update: manifest failed: " + reason);
        if (interactive) {
            refresh();
            Message(ICON_WARNING, "Обновление",
                    ("Не удалось проверить обновления: " + reason).c_str(), 7000);
        }
        return;
    }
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
    if (!info.notes.empty()) question += "\\n\\n" + info.notes;
    int choice = DialogSynchro(ICON_QUESTION, "Обновление", question.c_str(), "Обновить", "Позже",
                               nullptr);
    if (choice == 1) applyUpdate(info);
}

void onUpdateCheckTimer() {
    ClearTimer(onUpdateCheckTimer);
    if (g.cfg.lastUpdateCheck == todayStamp()) return;
    if (!ensureNetwork(false)) return;
    runUpdateCheck(false);
}

void drawSettings() {'''
if anchor not in text:
    raise SystemExit("drawSettings anchor not found")
text = text.replace(anchor, add, 1)

# ---- settings: update row + tighter blocks, hint replaced
old = '''    button(MARGIN, y, 300, 100, "FB2", A_TOGGLE_FORMAT, fb2);
    button(MARGIN + 320, y, 300, 100, "EPUB", A_TOGGLE_FORMAT, !fb2);
    y += 130;


    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Папка для книг: " + g.cfg.books, g.fontSmall,
         DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
    y += 55;
    text(MARGIN, y, g.width - 2 * MARGIN, 60, "Служебные файлы: " + g.cfg.home, g.fontSmall,
         DGRAY, ALIGN_LEFT | VALIGN_MIDDLE);
    y += 70;
    button(MARGIN, y, g.width - 2 * MARGIN, 100, "Выйти из аккаунта (сбросить cookies)", A_LOGOUT,
           false);
    y += 120;
    text(MARGIN, y, g.width - 2 * MARGIN, 140,
         "Скачиваются только книги, доступные вашему аккаунту. Пароль не хранится: остаются "
         "только cookies сессии.",
         g.fontSmall, DGRAY, ALIGN_LEFT | VALIGN_TOP);
    footerBack();
'''
new = '''    button(MARGIN, y, 300, 100, "FB2", A_TOGGLE_FORMAT, fb2);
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
'''
if old not in text:
    raise SystemExit("settings tail block not found")
text = text.replace(old, new)

# ---- settings blocks: tighter gaps (130 -> 116) inside drawSettings only
start = text.find("void drawSettings() {")
end = text.find("footerBack();", start)
if start < 0 or end < 0:
    raise SystemExit("drawSettings span not found")
segment = text[start:end].replace("    y += 130;", "    y += 116;")
text = text[:start] + segment + text[end:]

# ---- action
old = '''        case A_CHECK_UPDATE:'''
if old not in text:
    old_action = '''        case A_CONTINUE: {'''
    new_action = '''        case A_CHECK_UPDATE:
            runUpdateCheck(true);
            return;
        case A_CONTINUE: {'''
    if old_action not in text:
        raise SystemExit("action anchor not found")
    text = text.replace(old_action, new_action, 1)

# ---- start-up: configure the HTTP handle and schedule the daily check
old = '''            g.gridMode = g.cfg.libraryGrid;
            SetWeakTimer("home_sync", onHomeSyncTimer, 1200);
'''
new = '''            g.gridMode = g.cfg.libraryGrid;
            g.updateHttp.configure(g.cfg.cookiesPath(), "");
            SetWeakTimer("home_sync", onHomeSyncTimer, 1200);
            SetWeakTimer("update_check", onUpdateCheckTimer, 3000);
'''
if old not in text:
    raise SystemExit("init anchor not found")
text = text.replace(old, new, 1)

# ---- after a library sync the network is surely up: try the daily check too
old = '''        // The site has just answered: refresh the home card from it as well.
        SetWeakTimer("home_sync", onHomeSyncTimer, 250);
        return;
'''
new = '''        // The site has just answered: refresh the home card from it as well.
        SetWeakTimer("home_sync", onHomeSyncTimer, 250);
        SetWeakTimer("update_check", onUpdateCheckTimer, 250);
        return;
'''
if old not in text:
    raise SystemExit("syncLibrary block not found")
text = text.replace(old, new)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("OTA wired into main")
