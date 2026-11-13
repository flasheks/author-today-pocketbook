// InkView-side probe: does a sideloaded InkView app run, and do events arrive?
// Writes /mnt/ext1/system/ink_probe.log on start and on every event.
#include <inkview.h>

#include <cstdio>

static void logLine(const char *fmt, int a, int b) {
    FILE *f = fopen("/mnt/ext1/system/ink_probe.log", "a");
    if (!f) return;
    fprintf(f, fmt, a, b);
    fclose(f);
}

static int Handler(int type, int par1, int par2) {
    unsigned char type8 = (unsigned char)type;
    logLine("event %d\n", type8, 0);
    if (type == EVT_INIT) {
        OpenScreen();
        ClearScreen();
        SetFont(OpenFont(DEFAULTFONTB, 60, 1), BLACK);
        DrawTextRect(0, 600, ScreenWidth(), 120, (char *)"ink probe works", ALIGN_CENTER | VALIGN_MIDDLE);
        FullUpdate();
    }
    (void)par1;
    (void)par2;
    return 0;
}

int main(int argc, char **argv) {
    logLine("ink main argc=%d\n", argc, 0);
    (void)argv;
    InkViewMain(Handler);
    return 0;
}
