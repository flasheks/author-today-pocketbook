// Headless InkView simulation: lets the real .app run under qemu-arm on a PC.
//
// The stub implements the 22 libinkview functions the app uses, draws into a
// grayscale framebuffer and dumps PNG screenshots, so layout and screen flow can be
// checked without the device. Text is rendered with a tiny 3x5 font; Cyrillic is
// transliterated, and every DrawTextRect call is also printed to stderr.
//
// Driven by scripts/run_stub.sh.

#include <inkview.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>



namespace {

int g_width = 1264;
int g_height = 1680;
std::vector<unsigned char> g_pixels;
int g_color = 0;
const ifont *g_font = nullptr;
int g_frame = 0;

// ---------------------------------------------------------------- tiny 3x5 font
// One row = 3 bits, MSB is the left pixel.
struct Glyph {
    const char *ch;
    unsigned short rows[5];
};
const Glyph kGlyphs[] = {
    {"A", {0x2, 0x5, 0x7, 0x5, 0x5}}, {"B", {0x6, 0x5, 0x6, 0x5, 0x6}},
    {"C", {0x3, 0x4, 0x4, 0x4, 0x3}}, {"D", {0x6, 0x5, 0x5, 0x5, 0x6}},
    {"E", {0x7, 0x4, 0x6, 0x4, 0x7}}, {"F", {0x7, 0x4, 0x6, 0x4, 0x4}},
    {"G", {0x3, 0x4, 0x5, 0x5, 0x3}}, {"H", {0x5, 0x5, 0x7, 0x5, 0x5}},
    {"I", {0x7, 0x2, 0x2, 0x2, 0x7}}, {"J", {0x1, 0x1, 0x1, 0x5, 0x2}},
    {"K", {0x5, 0x5, 0x6, 0x5, 0x5}}, {"L", {0x4, 0x4, 0x4, 0x4, 0x7}},
    {"M", {0x5, 0x7, 0x7, 0x5, 0x5}}, {"N", {0x5, 0x7, 0x7, 0x7, 0x5}},
    {"O", {0x2, 0x5, 0x5, 0x5, 0x2}}, {"P", {0x6, 0x5, 0x6, 0x4, 0x4}},
    {"Q", {0x2, 0x5, 0x5, 0x6, 0x3}}, {"R", {0x6, 0x5, 0x6, 0x5, 0x5}},
    {"S", {0x3, 0x4, 0x2, 0x1, 0x6}}, {"T", {0x7, 0x2, 0x2, 0x2, 0x2}},
    {"U", {0x5, 0x5, 0x5, 0x5, 0x3}}, {"V", {0x5, 0x5, 0x5, 0x5, 0x2}},
    {"W", {0x5, 0x5, 0x7, 0x7, 0x5}}, {"X", {0x5, 0x5, 0x2, 0x5, 0x5}},
    {"Y", {0x5, 0x5, 0x2, 0x2, 0x2}}, {"Z", {0x7, 0x1, 0x2, 0x4, 0x7}},
    {"0", {0x7, 0x5, 0x5, 0x5, 0x7}}, {"1", {0x2, 0x6, 0x2, 0x2, 0x7}},
    {"2", {0x6, 0x1, 0x2, 0x4, 0x7}}, {"3", {0x6, 0x1, 0x2, 0x1, 0x6}},
    {"4", {0x5, 0x5, 0x7, 0x1, 0x1}}, {"5", {0x7, 0x4, 0x6, 0x1, 0x6}},
    {"6", {0x3, 0x4, 0x7, 0x5, 0x7}}, {"7", {0x7, 0x1, 0x2, 0x2, 0x2}},
    {"8", {0x7, 0x5, 0x7, 0x5, 0x7}}, {"9", {0x7, 0x5, 0x7, 0x1, 0x6}},
    {"-", {0x0, 0x0, 0x7, 0x0, 0x0}}, {".", {0x0, 0x0, 0x0, 0x0, 0x2}},
    {":", {0x0, 0x2, 0x0, 0x2, 0x0}}, {"/", {0x1, 0x1, 0x2, 0x4, 0x4}},
    {"(", {0x1, 0x2, 0x2, 0x2, 0x1}}, {")", {0x4, 0x2, 0x2, 0x2, 0x4}},
    {"!", {0x2, 0x2, 0x2, 0x0, 0x2}}, {"?", {0x6, 0x1, 0x2, 0x0, 0x2}},
    {"+", {0x0, 0x2, 0x7, 0x2, 0x0}}, {",", {0x0, 0x0, 0x0, 0x2, 0x4}},
    {" ", {0, 0, 0, 0, 0}},
};

const unsigned short *glyphFor(unsigned cp) {
    static unsigned short empty[5] = {0, 0, 0, 0, 0};
    char latin = 0;
    if (cp < 128) {
        latin = (char)cp;
        if (latin >= 'a' && latin <= 'z') latin = (char)(latin - 'a' + 'A');
    } else {
        // Crude Cyrillic -> Latin so screenshots stay readable.
        switch (cp) {
            case 0x410: case 0x430: latin = 'A'; break;
            case 0x411: case 0x431: latin = 'B'; break;
            case 0x412: case 0x432: latin = 'V'; break;
            case 0x413: case 0x433: latin = 'G'; break;
            case 0x414: case 0x434: latin = 'D'; break;
            case 0x415: case 0x435: case 0x401: case 0x451: latin = 'E'; break;
            case 0x416: case 0x436: latin = 'J'; break;
            case 0x417: case 0x437: latin = 'Z'; break;
            case 0x418: case 0x438: latin = 'I'; break;
            case 0x419: case 0x439: latin = 'J'; break;
            case 0x41A: case 0x43A: latin = 'K'; break;
            case 0x41B: case 0x43B: latin = 'L'; break;
            case 0x41C: case 0x43C: latin = 'M'; break;
            case 0x41D: case 0x43D: latin = 'N'; break;
            case 0x41E: case 0x43E: latin = 'O'; break;
            case 0x41F: case 0x43F: latin = 'P'; break;
            case 0x420: case 0x440: latin = 'R'; break;
            case 0x421: case 0x441: latin = 'S'; break;
            case 0x422: case 0x442: latin = 'T'; break;
            case 0x423: case 0x443: latin = 'U'; break;
            case 0x424: case 0x444: latin = 'F'; break;
            case 0x425: case 0x445: latin = 'H'; break;
            case 0x426: case 0x446: latin = 'C'; break;
            case 0x427: case 0x447: latin = '4'; break;
            case 0x428: case 0x448: latin = 'W'; break;
            case 0x429: case 0x449: latin = 'W'; break;
            case 0x42B: case 0x44B: latin = 'Y'; break;
            case 0x42D: case 0x44D: latin = 'E'; break;
            case 0x42E: case 0x44E: latin = 'U'; break;
            case 0x42F: case 0x44F: latin = 'R'; break;
            case 0x2014: case 0x2013: latin = '-'; break;
            case 0xAB: case 0xBB: case 0x201E: case 0x201C: latin = '.'; break;
            case 0x2116: latin = 'N'; break;
            default: latin = '?'; break;
        }
    }
    for (size_t i = 0; i < sizeof(kGlyphs) / sizeof(kGlyphs[0]); i++) {
        if (kGlyphs[i].ch[0] == latin) return kGlyphs[i].rows;
    }
    return empty;
}

unsigned decodeUtf8(const char *s, size_t &i) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { i++; return c; }
    int extra = 0;
    unsigned cp = 0;
    if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; }
    else { i++; return '?'; }
    for (int k = 1; k <= extra; k++) {
        if (!s[i + k]) { i++; return '?'; }
        cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
    }
    i += extra + 1;
    return cp;
}

// ---------------------------------------------------------------- framebuffer

unsigned char grayOf(int color) {
    if (color == 0) return 0;
    if (color == 0xFFFFFF) return 255;
    return (unsigned char)((color >> 16) & 0xFF);
}

void setPixel(int x, int y, unsigned char v) {
    if (x < 0 || y < 0 || x >= g_width || y >= g_height) return;
    g_pixels[(size_t)y * g_width + x] = v;
}

void fillRect(int x, int y, int w, int h, unsigned char v) {
    if (w <= 0 || h <= 0) return;
    int x0 = std::max(0, x), y0 = std::max(0, y);
    int x1 = std::min(g_width, x + w), y1 = std::min(g_height, y + h);
    for (int yy = y0; yy < y1; yy++) {
        unsigned char *row = &g_pixels[(size_t)yy * g_width];
        for (int xx = x0; xx < x1; xx++) row[xx] = v;
    }
}

int textWidthOf(const std::string &text, int scale) {
    int glyphs = 0;
    for (size_t i = 0; i < text.size();) {
        decodeUtf8(text.c_str(), i);
        glyphs++;
    }
    return glyphs * 4 * scale;
}

// Draws one line, returns the x cursor after the last glyph.
int drawLineOfText(int x, int y, const std::string &text, int scale, unsigned char v) {
    int cursor = x;
    for (size_t i = 0; i < text.size();) {
        unsigned cp = decodeUtf8(text.c_str(), i);
        const unsigned short *rows = glyphFor(cp);
        for (int row = 0; row < 5; row++) {
            for (int col = 0; col < 3; col++) {
                bool on = (rows[row] >> (2 - col)) & 1;
                if (!on) continue;
                fillRect(cursor + col * scale, y + row * scale, scale, scale, v);
            }
        }
        cursor += 4 * scale;
    }
    return cursor;
}

// Simple greedy word wrap; returns the height used.
int renderText(int x, int y, int w, int h, const std::string &text, int scale, int flags) {
    unsigned char v = grayOf(g_color);
    int lineHeight = 7 * scale;
    std::vector<std::string> lines;
    std::string current;
    size_t i = 0;
    while (i < text.size()) {
        // take one word
        size_t start = i;
        while (i < text.size() && text[i] != ' ' && text[i] != '\n') i++;
        std::string word = text.substr(start, i - start);
        bool newline = false;
        if (i < text.size() && text[i] == '\n') newline = true;
        if (i < text.size()) i++;
        std::string candidate = current.empty() ? word : current + " " + word;
        if (textWidthOf(candidate, scale) > w && !current.empty()) {
            lines.push_back(current);
            current = word;
        } else {
            current = candidate;
        }
        if (newline) {
            lines.push_back(current);
            current.clear();
        }
    }
    if (!current.empty()) lines.push_back(current);

    int totalHeight = (int)lines.size() * lineHeight;
    int top = y;
    if (flags & VALIGN_MIDDLE) top = y + (h - totalHeight) / 2;
    else if (flags & VALIGN_BOTTOM) top = y + h - totalHeight;

    for (size_t n = 0; n < lines.size(); n++) {
        int lineWidth = textWidthOf(lines[n], scale);
        int left = x;
        if (flags & ALIGN_CENTER) left = x + (w - lineWidth) / 2;
        else if (flags & ALIGN_RIGHT) left = x + w - lineWidth;
        drawLineOfText(left, top + (int)n * lineHeight, lines[n], scale, v);
    }
    return (top + totalHeight) - y;
}

// ---------------------------------------------------------------- PNG output

unsigned long crcTable[256];
bool crcReady = false;

void initCrc() {
    for (unsigned long n = 0; n < 256; n++) {
        unsigned long c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320UL ^ (c >> 1) : c >> 1;
        crcTable[n] = c;
    }
    crcReady = true;
}

unsigned long crc32Of(const unsigned char *data, size_t len) {
    if (!crcReady) initCrc();
    unsigned long c = 0xFFFFFFFFUL;
    for (size_t i = 0; i < len; i++) c = crcTable[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFUL;
}

unsigned long adler32Of(const unsigned char *data, size_t len) {
    unsigned long a = 1, b = 0;
    for (size_t i = 0; i < len; i++) {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

void putBE32(FILE *f, unsigned long v) {
    fputc((int)((v >> 24) & 0xFF), f);
    fputc((int)((v >> 16) & 0xFF), f);
    fputc((int)((v >> 8) & 0xFF), f);
    fputc((int)(v & 0xFF), f);
}

void writeChunk(FILE *f, const char *type, const std::vector<unsigned char> &data) {
    putBE32(f, (unsigned long)data.size());
    std::vector<unsigned char> crcInput(type, type + 4);
    crcInput.insert(crcInput.end(), data.begin(), data.end());
    fwrite(type, 1, 4, f);
    if (!data.empty()) fwrite(data.data(), 1, data.size(), f);
    putBE32(f, crc32Of(crcInput.data(), crcInput.size()));
}

bool writePng(const std::string &path) {
    std::vector<unsigned char> raw;
    raw.reserve((size_t)(g_width + 1) * g_height);
    for (int y = 0; y < g_height; y++) {
        raw.push_back(0);  // filter: none
        raw.insert(raw.end(), &g_pixels[(size_t)y * g_width], &g_pixels[(size_t)y * g_width] + g_width);
    }

    std::vector<unsigned char> z;
    z.push_back(0x78);
    z.push_back(0x01);
    size_t pos = 0;
    const size_t maxBlock = 65535;
    while (pos < raw.size()) {
        size_t n = std::min(maxBlock, raw.size() - pos);
        bool last = (pos + n == raw.size());
        z.push_back(last ? 0x01 : 0x00);
        z.push_back((unsigned char)(n & 0xFF));
        z.push_back((unsigned char)((n >> 8) & 0xFF));
        unsigned short nlen = (unsigned short)~n;
        z.push_back((unsigned char)(nlen & 0xFF));
        z.push_back((unsigned char)((nlen >> 8) & 0xFF));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    }
    unsigned long adler = adler32Of(raw.data(), raw.size());
    z.push_back((unsigned char)((adler >> 24) & 0xFF));
    z.push_back((unsigned char)((adler >> 16) & 0xFF));
    z.push_back((unsigned char)((adler >> 8) & 0xFF));
    z.push_back((unsigned char)(adler & 0xFF));

    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return false;
    static const unsigned char sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    fwrite(sig, 1, 8, f);

    std::vector<unsigned char> ihdr;
    ihdr.push_back((unsigned char)((g_width >> 24) & 0xFF));
    ihdr.push_back((unsigned char)((g_width >> 16) & 0xFF));
    ihdr.push_back((unsigned char)((g_width >> 8) & 0xFF));
    ihdr.push_back((unsigned char)(g_width & 0xFF));
    ihdr.push_back((unsigned char)((g_height >> 24) & 0xFF));
    ihdr.push_back((unsigned char)((g_height >> 16) & 0xFF));
    ihdr.push_back((unsigned char)((g_height >> 8) & 0xFF));
    ihdr.push_back((unsigned char)(g_height & 0xFF));
    ihdr.push_back(8);   // bit depth
    ihdr.push_back(0);   // grayscale
    ihdr.push_back(0);   // deflate
    ihdr.push_back(0);   // filter method
    ihdr.push_back(0);   // no interlace
    writeChunk(f, "IHDR", ihdr);
    writeChunk(f, "IDAT", z);
    writeChunk(f, "IEND", std::vector<unsigned char>());
    fclose(f);
    return true;
}

void snapshot(const std::string &name) {
    std::string dir = getenv("AT_SHOTS") ? getenv("AT_SHOTS") : "/tmp/at-shots";
    std::string path = dir + "/" + name + ".png";
    if (writePng(path)) fprintf(stderr, "[stub] shot %s\n", path.c_str());
    else fprintf(stderr, "[stub] failed to write %s\n", path.c_str());
}

// ---------------------------------------------------------------- scenario

void runScenario(iv_handler h) {
    const char *scenario = getenv("AT_SCENARIO");
    if (!scenario) scenario = "/tmp/at-scenario.txt";
    FILE *f = fopen(scenario, "r");
    h(EVT_INIT, 0, 0);
    h(EVT_SHOW, 0, 0);
    if (!f) {
        fprintf(stderr, "[stub] no scenario file, only init+show\n");
        snapshot("00-home");
        h(EVT_EXIT, 0, 0);
        return;
    }
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        std::string cmd = line;
        while (!cmd.empty() && (cmd[cmd.size() - 1] == '\n' || cmd[cmd.size() - 1] == '\r' ||
                                cmd[cmd.size() - 1] == ' '))
            cmd.erase(cmd.size() - 1);
        if (cmd.empty() || cmd[0] == '#') continue;
        if (cmd == "show") {
            h(EVT_SHOW, 0, 0);
        } else if (cmd.compare(0, 5, "shot ") == 0) {
            g_frame++;
            snapshot(cmd.substr(5));
        } else if (cmd.compare(0, 6, "touch ") == 0) {
            int x = 0, y = 0;
            sscanf(cmd.c_str(), "touch %d %d", &x, &y);
            h(EVT_POINTERUP, x, y);
        } else if (cmd.compare(0, 5, "size ") == 0) {
            int nw = 0, nh = 0;
            sscanf(cmd.c_str(), "size %d %d", &nw, &nh);
            if (nw > 0 && nh > 0) {
                g_width = nw;
                g_height = nh;
                g_pixels.assign((size_t)nw * nh, 255);
                fprintf(stderr, "[stub] resized to %dx%d\n", nw, nh);
                h(EVT_ORIENTATION, 0, 0);
            }
        } else if (cmd.compare(0, 7, "repeat ") == 0) {
            int count = 0, x = 0, y = 0;
            char action[32] = {0};
            sscanf(cmd.c_str(), "repeat %d %31s %d %d", &count, action, &x, &y);
            if (strcmp(action, "touch") == 0) {
                for (int i = 0; i < count; i++) h(EVT_POINTERUP, x, y);
            }

        } else if (cmd.compare(0, 6, "swipe ") == 0) {
            int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
            sscanf(cmd.c_str(), "swipe %d %d %d %d", &x1, &y1, &x2, &y2);
            fprintf(stderr, "[stub] swipe %d,%d -> %d,%d\n", x1, y1, x2, y2);
            h(EVT_POINTERDOWN, x1, y1);
            for (int step = 1; step <= 4; step++) {
                int x = x1 + (x2 - x1) * step / 4;
                int y = y1 + (y2 - y1) * step / 4;
                h(EVT_POINTERMOVE, x, y);
            }
            h(EVT_POINTERUP, x2, y2);
        } else if (cmd.compare(0, 6, "event ") == 0) {
            int t = 0;
            sscanf(cmd.c_str(), "event %d", &t);
            fprintf(stderr, "[stub] event %d\n", t);
            h(t, 0, 0);
        } else if (cmd.compare(0, 4, "key ") == 0) {
            int k = 0;
            sscanf(cmd.c_str(), "key %d", &k);
            h(EVT_KEYPRESS, k, 0);
        } else if (cmd == "quit") {
            break;
        }
    }
    fclose(f);
    h(EVT_EXIT, 0, 0);
    fprintf(stderr, "[stub] scenario finished, %d screenshot(s)\n", g_frame);
}

} // namespace

extern "C" {

void OpenScreen() {
    if (!getenv("AT_STUB_W")) {
        const char *w = getenv("AT_STUB_W");
        (void)w;
    }
    if (getenv("AT_STUB_WIDTH")) g_width = atoi(getenv("AT_STUB_WIDTH"));
    if (getenv("AT_STUB_HEIGHT")) g_height = atoi(getenv("AT_STUB_HEIGHT"));
    g_pixels.assign((size_t)g_width * g_height, 255);
    fprintf(stderr, "[stub] OpenScreen %dx%d\n", g_width, g_height);
}

int ScreenWidth() { return g_width; }
int ScreenHeight() { return g_height; }

ifont *OpenFont(const char *name, int size, int aa) {
    ifont *font = (ifont *)calloc(1, sizeof(ifont));
    font->name = (char *)(name ? name : "stub");
    font->family = font->name;
    font->size = size;
    font->aa = (unsigned char)aa;
    font->height = size > 8 ? size : 8;
    font->linespacing = font->height + 4;
    font->baseline = font->height - 2;
    return font;
}

// Same as OpenFont, but with an explicit line height (the reader uses 1.2 em).
ifont *OpenFontEx(const char *name, int size, int lineHeight, int aa) {
    ifont *font = OpenFont(name, size, aa);
    if (font && lineHeight > 0) font->linespacing = lineHeight;
    return font;
}

char *iv_get_default_font(FONT_TYPE fonttype) {
    (void)fonttype;
    return (char *)"Roboto";
}

void SetFont(const ifont *font, int color) {
    g_font = font;
    g_color = color;
}

// Approximate monospace metrics: the stub's font is a fixed grid, so half the
// font size per character is close enough for the app's line wrapping and lets the
// simulator exercise pagination the same way the device does.
static int stubCharWidth() {
    int size = g_font && g_font->size > 0 ? g_font->size : 30;
    return size / 2 > 0 ? size / 2 : 1;
}

int StringWidth(const char *s) {
    if (!s) return 0;
    int width = 0;
    for (const char *p = s; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if ((c & 0xC0) == 0x80) continue;  // UTF-8 continuation byte
        width += stubCharWidth();
    }
    return width;
}

int StringWidthExt(const char *s, int l) {
    if (!s) return 0;
    std::string cut(s, (size_t)(l > 0 ? l : 0));
    return StringWidth(cut.c_str());
}

int CharWidth(unsigned short c) {
    (void)c;
    return stubCharWidth();
}

char *DrawTextRect(int x, int y, int w, int h, const char *s, int flags) {
    if (!s) return (char *)s;
    fprintf(stderr, "[stub] text %d,%d,%d,%d: %s\n", x, y, w, h, s);
    int size = g_font && g_font->size > 0 ? g_font->size : 30;
    int scale = std::max(1, size / 8);
    if (g_pixels.empty()) g_pixels.assign((size_t)g_width * g_height, 255);
    renderText(x, y, w, h, s, scale, flags);
    return (char *)s;
}

void DrawLine(int x1, int y1, int x2, int y2, int color) {
    unsigned char v = grayOf(color);
    int dx = abs(x2 - x1), dy = abs(y2 - y1);
    int sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1;
    int err = dx - dy;
    for (;;) {
        setPixel(x1, y1, v);
        if (x1 == x2 && y1 == y2) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x1 += sx; }
        if (e2 < dx) { err += dx; y1 += sy; }
    }
}

void DrawRect(int x, int y, int w, int h, int color) {
    DrawLine(x, y, x + w - 1, y, color);
    DrawLine(x, y + h - 1, x + w - 1, y + h - 1, color);
    DrawLine(x, y, x, y + h - 1, color);
    DrawLine(x + w - 1, y, x + w - 1, y + h - 1, color);
}

void FillArea(int x, int y, int w, int h, int color) { fillRect(x, y, w, h, grayOf(color)); }

void ClearScreen() {
    if (g_pixels.empty()) g_pixels.assign((size_t)g_width * g_height, 255);
    std::fill(g_pixels.begin(), g_pixels.end(), (unsigned char)255);
}

void FullUpdate() {}
void PartialUpdate(int x, int y, int w, int h) {
    (void)x; (void)y; (void)w; (void)h;
}

// Networking: the simulator is always "online", so the app never blocks on Wi-Fi.
static iv_netinfo g_netinfo;

iv_netinfo *NetInfo() {
    memset(&g_netinfo, 0, sizeof(g_netinfo));
    g_netinfo.connected = 1;
    strncpy(g_netinfo.name, "stub-wifi", sizeof(g_netinfo.name) - 1);
    strncpy(g_netinfo.device, "wlan0", sizeof(g_netinfo.device) - 1);
    return &g_netinfo;
}

int NetConnect2(const char *name, int showHourglass) {
    fprintf(stderr, "[stub] NetConnect2(%s, %d)\n", name ? name : "(default)", showHourglass);
    return NET_OK;
}

int NetConnectSilent(const char *name) {
    fprintf(stderr, "[stub] NetConnectSilent(%s)\n", name ? name : "(default)");
    return NET_OK;
}

bool IsFlightModeEnabled() { return false; }

void OpenNetworkInfo() { fprintf(stderr, "[stub] OpenNetworkInfo()\n"); }

void InkViewMain(iv_handler h) { runScenario(h); }

void OpenKeyboard(const char *title, char *buffer, int maxlen, int flags,
                  iv_keyboardhandler hproc) {
    fprintf(stderr, "[stub] keyboard \"%s\" (flags 0x%x)\n", title ? title : "", flags);
    // AT_KEYBOARD_TEXTS is a '|'-separated queue: one entry per keyboard call.
    static int call = 0;
    static std::vector<std::string> queue;
    if (queue.empty()) {
        const char *all = getenv("AT_KEYBOARD_TEXTS");
        if (!all) all = getenv("AT_KEYBOARD_TEXT");
        if (all) {
            std::string remaining = all;
            size_t pos = 0;
            while (pos <= remaining.size()) {
                size_t bar = remaining.find('|', pos);
                if (bar == std::string::npos) {
                    queue.push_back(remaining.substr(pos));
                    break;
                }
                queue.push_back(remaining.substr(pos, bar - pos));
                pos = bar + 1;
            }
        }
    }
    if (call < (int)queue.size() && buffer && maxlen > 0) {
        strncpy(buffer, queue[call].c_str(), (size_t)maxlen);
        buffer[maxlen] = 0;
        fprintf(stderr, "[stub] typed \"%s\"\n", buffer);
    }
    call++;
    if (hproc) hproc(buffer);
}

void Message(int icon, const char *title, const char *text, int timeout) {
    fprintf(stderr, "[stub] message(%d,%d) %s | %s\n", icon, timeout, title ? title : "",
            text ? text : "");
}

int DialogSynchro(int icon, const char *title, const char *text, const char *button1,
                  const char *button2, const char *button3) {
    fprintf(stderr, "[stub] dialog(%d) %s | %s [%s][%s][%s]\n", icon, title ? title : "",
            text ? text : "", button1 ? button1 : "", button2 ? button2 : "",
            button3 ? button3 : "");
    return 1;  // "Открыть"
}

// The firmware status panel: the real device shifts the framebuffer by the panel
// height unless PANEL_NO_FB_OFFSET is passed; the stub simply reports no offset.
int GetPanelType() { return 0; }
void SetPanelType(int type) { fprintf(stderr, "[stub] SetPanelType(%d)\n", type); }
int PanelHeight() { return 0; }
int PanelHeightFBOffset() { return 0; }


// Weak timers: fired at once so the UI code path stays synchronous in the stub.
static iv_timerproc g_weakTimer = nullptr;

void SetWeakTimer(const char *name, iv_timerproc tproc, int ms) {
    (void)name;
    (void)ms;
    fprintf(stderr, "[stub] SetWeakTimer(%s, %d)\n", name ? name : "", ms);
    g_weakTimer = tproc;
    if (tproc) tproc();
}

void ClearTimer(iv_timerproc tproc) {
    if (g_weakTimer == tproc) g_weakTimer = nullptr;
}

namespace {
ImageSignatureType signatureOf(const char *path) {
    std::string name = path ? path : "";
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".png") == 0) return kImgTypePNG;
    if (name.size() > 4 && (name.compare(name.size() - 4, 4, ".jpg") == 0 ||
                            name.compare(name.size() - 5, 5, ".jpeg") == 0)) {
        return kImgTypeJPG;
    }
    return kImgTypeUnknown;
}
}  // namespace

// The stub reports a 4-bit canvas like the Era framebuffer.
static icanvas g_stubCanvas;

icanvas *GetCanvas() {
    g_stubCanvas.width = g_width;
    g_stubCanvas.height = g_height;
    g_stubCanvas.scanline = g_width / 2;
    g_stubCanvas.depth = 4;
    g_stubCanvas.clipx1 = 0;
    g_stubCanvas.clipx2 = g_width;
    g_stubCanvas.clipy1 = 0;
    g_stubCanvas.clipy2 = g_height;
    g_stubCanvas.addr = nullptr;
    return &g_stubCanvas;
}

ImageSignatureType GetImageType(const char *path) {
    fprintf(stderr, "[stub] GetImageType(%s)\n", path ? path : "");
    return signatureOf(path);
}

ibitmap *LoadPNG(const char *path, int dither) {
    (void)dither;
    fprintf(stderr, "[stub] LoadPNG(%s)\n", path ? path : "");
    return nullptr;
}

ibitmap *LoadPNGStretch(const char *path, int width, int height, int proportional, int dither) {
    (void)width;
    (void)height;
    (void)proportional;
    (void)dither;
    fprintf(stderr, "[stub] LoadPNGStretch(%s)\n", path ? path : "");
    return nullptr;
}

ibitmap *LoadJPEG(const char *path, int w, int h, int br, int co, int proportional) {
    (void)w;
    (void)h;
    (void)br;
    (void)co;
    (void)proportional;
    fprintf(stderr, "[stub] LoadJPEG(%s)\n", path ? path : "");
    return nullptr;
}

ibitmap *LoadImageToFormat(const char *path, PixelFormat format) {
    (void)format;
    fprintf(stderr, "[stub] LoadImageToFormat(%s)\n", path ? path : "");
    return nullptr;
}

ibitmap *CopyBitmapDepth8To4(const ibitmap *bmp) {
    (void)bmp;
    return nullptr;
}

// Images are not decoded by the stub: the UI falls back to placeholders, but the app
// still exercises the "try to load" path and can be tested by the files it writes.
ibitmap *LoadBitmap(const char *filename) {
    fprintf(stderr, "[stub] LoadBitmap(%s)\n", filename ? filename : "");
    return nullptr;
}

void StretchBitmap(int x, int y, int w, int h, const ibitmap *src, int flags) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)src;
    (void)flags;
}

void DrawBitmap(int x, int y, const ibitmap *b) {
    (void)x;
    (void)y;
    (void)b;
}

void OpenFontSelector(const char *title, const char *font, int with_size,
                      iv_fontselecthandler hproc) {
    fprintf(stderr, "[stub] OpenFontSelector(%s, %s, %d)\n", title ? title : "",
            font ? font : "", with_size);
    if (hproc) {
        char fake[] = "NotoSerif";
        hproc(fake, fake, fake, fake);
    }
}

void OpenControlPanel(control_panel *ctx) {
    (void)ctx;
    fprintf(stderr, "[stub] OpenControlPanel (system shade)\n");
}

void CloseApp() {
    fprintf(stderr, "[stub] CloseApp\n");
    exit(0);
}

int OpenBook(const char *path, const char *parameters, int flags) {
    fprintf(stderr, "[stub] OpenBook(%s, %s, %d)\n", path ? path : "(null)",
            parameters ? parameters : "(null)", flags);
    return 0;
}

void AddLastOpen(const char *path) {
    fprintf(stderr, "[stub] AddLastOpen(%s)\n", path ? path : "(null)");
}

void BookPreparing(const char *path) {
    fprintf(stderr, "[stub] BookPreparing(%s)\n", path ? path : "(null)");
}

void BookReady(const char *path) {
    fprintf(stderr, "[stub] BookReady(%s)\n", path ? path : "(null)");
}

} // extern "C"
