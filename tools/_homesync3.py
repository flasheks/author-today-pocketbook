#!/usr/bin/env python3
"""Home sync also runs after a library sync (the Wi-Fi may only be on from then)."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/app/src/main.cpp"

with io.open(PATH, encoding="utf-8") as handle:
    text = handle.read()

old = '''void onHomeSyncTimer() {
    ClearTimer(onHomeSyncTimer);
    if (g.screen != SC_HOME) return;
'''
new = '''void onHomeSyncTimer() {
    ClearTimer(onHomeSyncTimer);
    // Allowed from the library too: the Wi-Fi usually comes up there, and by the time the
    // user returns home the card is already refreshed.
    if (g.screen != SC_HOME && g.screen != SC_LIBRARY) return;
'''
if old not in text:
    raise SystemExit("timer block not found")
text = text.replace(old, new)

old = '''        g.status = "Полка «" + shelfLabel(g.libraryState) + "»: " +
                   std::to_string((int)g.works.size()) + " " +
                   util::pluralBooks((int)g.works.size());
        ensureCoversForPage();
        refresh();
        return;
'''
new = '''        g.status = "Полка «" + shelfLabel(g.libraryState) + "»: " +
                   std::to_string((int)g.works.size()) + " " +
                   util::pluralBooks((int)g.works.size());
        ensureCoversForPage();
        refresh();
        // The site has just answered: refresh the home card from it as well.
        SetWeakTimer("home_sync", onHomeSyncTimer, 250);
        return;
'''
if old not in text:
    raise SystemExit("syncLibrary block not found")
text = text.replace(old, new)

with io.open(PATH, "w", encoding="utf-8") as handle:
    handle.write(text)
print("home sync after library sync")
