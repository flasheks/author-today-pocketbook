/* Pure-C InkView probe: no libstdc++ at all.
 * Together with launch_probe.app (libc only) and ink_probe.app (InkView + C++),
 * this shows whether the 6.10 firmware is missing libinkview, libstdc++, or blocks
 * execution of sideloaded binaries altogether. */
#include <inkview.h>

#include <stdio.h>

static void log_line(const char *text) {
    FILE *f = fopen("/mnt/ext1/system/ink_probe_c.log", "a");
    if (!f) return;
    fputs(text, f);
    fclose(f);
}

static int handler(int type, int par1, int par2) {
    char buf[64];
    (void)par1;
    (void)par2;
    snprintf(buf, sizeof(buf), "event %d\n", type);
    log_line(buf);
    if (type == EVT_INIT) {
        OpenScreen();
        ClearScreen();
        SetFont(OpenFont(DEFAULTFONTB, 60, 1), BLACK);
        DrawTextRect(0, 600, ScreenWidth(), 120, "ink probe C works", ALIGN_CENTER | VALIGN_MIDDLE);
        FullUpdate();
    }
    return 0;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    log_line("ink_probe_c main entered\n");
    InkViewMain(handler);
    return 0;
}
