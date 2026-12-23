/* Pictures of a controller's buttons and of keys, drawn from outlines when they are first needed: sharp on a 4K screen, and the
   same whichever disc the game came from. They follow the original's: dark, with a rim and a little light from above. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "host_data.h"
#include "buttons.h"

/* ---- letters: lines on a grid 6 wide and 8 high, each point two digits; ~ before a point bends the line towards it ---- */
static const struct { const char* name; const char* lines; } letters[] = {
    {"A", "083068 1454"}, {"B", "080030~6062~643404 34~6466~683808"}, {"C", "62~6030~0004~0838~6866"}, {"D", "080020~6064~682808"}, {"E", "60000868 0454"},
    {"F", "600008 0454"}, {"G", "62~6030~0004~0838~68666434"}, {"H", "0008 6068 0464"}, {"I", "3038"}, {"J", "6066~6838~0806"}, {"K", "0008 6005 2368"},
    {"L", "000868"}, {"M", "0800356068"}, {"N", "08006860"}, {"O", "30~0004~0838~6864~6030"}, {"P", "080030~6062~643404"}, {"Q", "30~0004~0838~6864~6030 4669"},
    {"R", "080030~6062~643404 3468"}, {"S", "62~6030~0002~0434~6466~6838~0806"}, {"T", "0060 3038"}, {"U", "0005~0838~686560"}, {"V", "003860"}, {"W", "0018325860"},
    {"X", "0068 6008"}, {"Y", "003460 3438"}, {"Z", "00600868"}, {"0", "30~0004~0838~6864~6030"}, {"1", "123038"}, {"2", "02~0030~6062~640868"},
    {"3", "01~0030~6062~6434~6466~6838~0807"}, {"4", "48400565"}, {"5", "60000434~6466~6838~0807"}, {"6", "61~6030~0005~0838~6866~6434~0405"}, {"7", "006028"},
    {"8", "34~0402~0030~6062~6434~0406~0838~6866~6434"}, {"9", "63~6434~0402~0030~606263~6838~0807"},
    {"\xC3\x87", "62~6030~0004~0838~6866 383929"}, {"\xC3\x91", "08026862 1030~2050"},
    {"-", "1454"}, {"+", "3236 1454"}, {"=", "1353 1555"}, {",", "3729"}, {".", "3738"}, {"/", "6008"}, {"\\", "0068"}, {";", "3233 3729"}, {"'", "3032"}, {"[", "50202858"}, {"]", "10404818"},
    {"`", "2041"}, {"~", "05~1323~3545~5763"}, {"<", "510457"}, {">", "115417"}, {"\xC2\xB4", "4021"},
    {"^up", "3038 033063"}, {"^down", "3038 053865"}, {"^left", "0464 310437"}, {"^right", "0464 316437"}, {"^enter", "626505 320538"}, {"^space", "04066664"},
    {"^shift", "306444482824~2404 0430"}, {"^tab", "0454 315437 6167"}, {"^back", "0420606828 0428 3355 5335"}};

enum { MOST = 400 };
static struct { float a[2], b[2]; } line[MOST];
static int lines;
static float px, py, out[4];

static float clamp(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static void lay(float far, float r, float g, float b, float a) {        /* far: from the edge, inside is negative */
    a *= clamp(0.5f - far);
    float under = out[3] * (1 - a), all = a + under;
    if (all <= 0) return;
    out[0] = (r * a + out[0] * under) / all; out[1] = (g * a + out[1] * under) / all; out[2] = (b * a + out[2] * under) / all; out[3] = all;
}
static float to_line(float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, x = px - ax, y = py - ay, all = dx * dx + dy * dy, t = all > 0 ? clamp((x * dx + y * dy) / all) : 0;
    return hypotf(x - dx * t, y - dy * t);
}
static float disc(float x, float y, float r) { return hypotf(px - x, py - y) - r; }
static float block(float x, float y, float w, float h, float r) {       /* half its width and height, and how round its corners are */
    float dx = fabsf(px - x) - w + r, dy = fabsf(py - y) - h + r;
    return hypotf(fmaxf(dx, 0), fmaxf(dy, 0)) + fminf(fmaxf(dx, dy), 0) - r;
}
static float strokes(void) { float near = 1e6f; for (int i = 0; i < lines; i++) near = fminf(near, to_line(line[i].a[0], line[i].a[1], line[i].b[0], line[i].b[1])); return near; }
static void stroke(float ax, float ay, float bx, float by) { if (lines < MOST) { line[lines].a[0] = ax; line[lines].a[1] = ay; line[lines].b[0] = bx; line[lines++].b[1] = by; } }

static void letter(const char* s, float x, float y, float w, float h) {
    float last[2] = {0}, bend[2]; int going = 0, bent = 0;
    for (; *s; s++) {
        if (*s == ' ') { going = 0; continue; }
        if (*s == '~') { bend[0] = x + (s[1] - '0') * w / 6; bend[1] = y + (s[2] - '0') * h / 8; bent = 1; s += 2; continue; }
        float at[2] = {x + (s[0] - '0') * w / 6, y + (s[1] - '0') * h / 8}, from[2] = {last[0], last[1]};
        s++;
        if (going && bent) for (int i = 1; i <= 8; i++) {
            float t = i / 8.0f, u = 1 - t, nx = u * u * last[0] + 2 * u * t * bend[0] + t * t * at[0], ny = u * u * last[1] + 2 * u * t * bend[1] + t * t * at[1];
            stroke(from[0], from[1], nx, ny); from[0] = nx; from[1] = ny;
        } else if (going) stroke(last[0], last[1], at[0], at[1]);
        else stroke(at[0], at[1], at[0], at[1]);
        last[0] = at[0]; last[1] = at[1]; going = 1; bent = 0;
    }
}
static const char* lines_of(const char* s, int* size) {
    for (size_t i = 0; i < sizeof letters / sizeof *letters; i++) { size_t n = strlen(letters[i].name); if (letters[i].name[0] == '^' ? !strcmp(s, letters[i].name) : !strncmp(s, letters[i].name, n)) { *size = (int)n; return letters[i].lines; } }
    *size = 1; while ((s[*size] & 0xC0) == 0x80) ++*size;
    return "";
}
/* Around the middle; it gets narrower to stay within most. */
static void write(const char* s, float x, float y, float h, float most, float thick) {
    int n = 0, size;
    for (const char* c = s; *c; c += size, n++) lines_of(c, &size);
    if (n == 0) return;
    float w = h * 0.72f, gap = thick * 1.55f + h * 0.06f, all = n * w + (n - 1) * gap;
    if (all > most) { float k = (most - (n - 1) * gap) / (n * w); w *= k; all = most; }
    float at = x - all / 2;
    for (const char* c = s; *c; c += size, at += w + gap) { const char* l = lines_of(c, &size); letter(l, at, y - h / 2, w, h); }
}

/* ---- the pictures ---- */

enum { PLAIN, SYMBOL_CROSS, SYMBOL_CIRCLE, SYMBOL_SQUARE, SYMBOL_TRIANGLE };
static float thick;         /* half the width of the lines that were written */
static const float white[3] = {0.95f, 0.95f, 0.93f};
static float light_from_above(void) { return clamp(1 - (py - 12) / 104); }

static void ink(const float c[3]) { float d = strokes() - thick; lay(d - 2.5f, 0, 0, 0, 0.55f); lay(d, c[0], c[1], c[2], 1); }
static void dark_disc(void) {
    float l = light_from_above(), rim = 0.22f + 0.36f * l * l;
    lay(disc(64, 64, 57), 0.03f, 0.03f, 0.03f, 1); lay(disc(64, 64, 54), rim, rim, rim * 1.02f, 1); lay(disc(64, 64, 46), 0.05f, 0.05f, 0.055f, 1);
}
static void colour_disc(const float c[3]) {
    float l = light_from_above(), k = 0.62f + 0.42f * l, glow = 0.30f * clamp(1 - disc(54, 38, 0) / 40);
    lay(disc(64, 64, 57), 0.05f, 0.05f, 0.05f, 1);
    lay(disc(64, 64, 53), c[0] * k * 0.6f, c[1] * k * 0.6f, c[2] * k * 0.6f, 1);
    lay(disc(64, 64, 49), fminf(1, c[0] * k + glow), fminf(1, c[1] * k + glow), fminf(1, c[2] * k + glow), 1);
}
static void dark_block(float y, float w, float h, float r) {
    float l = clamp(1 - (py - (y - h)) / (2 * h)), rim = 0.18f + 0.42f * l * l;
    lay(block(64, y, w + 3, h + 3, r + 3), 0.03f, 0.03f, 0.03f, 1); lay(block(64, y, w, h, r), rim, rim, rim * 1.02f, 1); lay(block(64, y, w - 5, h - 5, r > 5 ? r - 5 : 1), 0.05f, 0.05f, 0.055f, 1);
}
static float triangle(float x, float y, float r) {        /* standing on its base; only its lines */
    float a = r * 0.92f, low = y + r * 0.62f;
    return fminf(to_line(x, y - r, x - a, low), fminf(to_line(x - a, low, x + a, low), to_line(x + a, low, x, y - r)));
}
static void symbol(int which) {
    static const float colour[5][3] = {{0}, {0.30f, 0.66f, 0.98f}, {0.96f, 0.33f, 0.28f}, {0.96f, 0.62f, 0.92f}, {0.25f, 0.93f, 0.30f}};
    const float* c = colour[which];
    float d = which == SYMBOL_CROSS ? fminf(to_line(46, 46, 82, 82), to_line(82, 46, 46, 82)) : which == SYMBOL_CIRCLE ? fabsf(disc(64, 64, 23))
        : which == SYMBOL_SQUARE ? fabsf(block(64, 64, 20, 20, 1)) : triangle(64, 65, 27);
    lay(d - 9, c[0], c[1], c[2], 0.16f); lay(d - 4.6f, c[0], c[1], c[2], 1);
}
static void arrows(int control) {
    float up = 64 - 52, d = fminf(block(64, 64, 17, 52, 6), block(64, 64, 52, 17, 6)), l = light_from_above();
    int k = control - CONTROL_UP; (void)up;
    lay(d - 3, 0.03f, 0.03f, 0.03f, 1); lay(d, 0.22f + 0.3f * l * l, 0.22f + 0.3f * l * l, 0.23f + 0.3f * l * l, 1); lay(d + 5, 0.07f, 0.07f, 0.075f, 1);
    static const float at[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
    for (int i = 0; i < 4; i++) {
        float x = 64 + at[i][0] * 33, y = 64 + at[i][1] * 33, u = (px - x) * at[i][0] + (py - y) * at[i][1], v = fabsf((px - x) * at[i][1] - (py - y) * at[i][0]);
        float tip = fmaxf((u + v * 1.1f - 9) * 0.67f, -u - 8), c = i == k ? 1 : 0.24f;
        if (i == k) lay(tip - 5, 1, 0.82f, 0.3f, 0.25f);
        lay(tip, c, c * (i == k ? 0.86f : 1), c * (i == k ? 0.42f : 1), 1);
    }
}

static void prepare(int look, int control, const char* key) {
    static const char* const playstation[CONTROLS] = {[CONTROL_L1] = "L1", [CONTROL_R1] = "R1", [CONTROL_L2] = "L2", [CONTROL_R2] = "R2", [CONTROL_L3] = "L3", [CONTROL_R3] = "R3"};
    static const char* const xbox[CONTROLS] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "L", "R"};
    static const char* const nintendo[CONTROLS] = {"B", "A", "Y", "X", "L", "R", "ZL", "ZR", "L", "R", "+", "-"};
    static const char* const paddles[] = {"P1", "P2", "P3", "P4"};
    lines = 0; thick = 5;
    if (look == LOOK_KEYS) {
        int size, n = 0;
        if (key == 0) key = "";
        for (const char* c = key; *c && *key != '^'; c += size, n++) lines_of(c, &size);
        if (*key == '^') { letter(lines_of(key, &size), 40, 34, 48, 44); return; }
        if (n > 3) thick = n > 4 ? 3.2f : 3.6f; else if (n > 1) thick = 4.4f;
        write(key, 64, 56, n == 1 ? 46 : n == 2 ? 38 : n == 3 ? 34 : 30, 78, thick);
        return;
    }
    if (look == LOOK_REMOTE || look == LOOK_TOUCH || control < 0 || control >= CONTROLS) return;
    const char* s = control >= CONTROL_P1 && control <= CONTROL_P4 ? paddles[control - CONTROL_P1] : (look == LOOK_PLAYSTATION ? playstation : look == LOOK_XBOX ? xbox : nintendo)[control];
    if (s == 0) return;
    int face = control <= CONTROL_NORTH, stick = control == CONTROL_L3 || control == CONTROL_R3;
    thick = face ? 6.2f : 4.8f;
    write(s, 64, 64, face ? 44 : stick ? 34 : control == CONTROL_START || control == CONTROL_SELECT ? 40 : 38, face ? 44 : stick ? 48 : 72, thick);
}

static void dot(int look, int control) {        /* one point of a picture */
    static const float xbox[4][3] = {{0.50f, 0.80f, 0.30f}, {0.95f, 0.27f, 0.14f}, {0.22f, 0.58f, 0.96f}, {1, 0.78f, 0.08f}}, black[3] = {0.04f, 0.04f, 0.04f};
    static const int symbols[4] = {SYMBOL_CROSS, SYMBOL_CIRCLE, SYMBOL_SQUARE, SYMBOL_TRIANGLE};
    if (look == LOOK_KEYS) {        /* a key from above: its side, and the hollow top a finger lies on */
        float l = clamp(1 - (py - 14) / 90);
        lay(block(64, 65, 55, 55, 13), 0.02f, 0.02f, 0.02f, 1);
        lay(block(64, 65, 52, 52, 11), 0.17f + 0.10f * l, 0.17f + 0.10f * l, 0.18f + 0.10f * l, 1);
        lay(block(64, 57, 45, 42, 9), 0.46f + 0.22f * l, 0.46f + 0.22f * l, 0.47f + 0.22f * l, 1);
        lay(block(64, 58, 43, 41, 8), 0.27f + 0.05f * l, 0.27f + 0.05f * l, 0.285f + 0.05f * l, 1);
        ink(white);
        return;
    }
    if (look == LOOK_REMOTE) {
        dark_disc();
        if (control == CONTROL_START) { lay(fmaxf(fabsf(py - 64) * 0.86f + (px - 64) * 0.5f - 7, 46 - px), 0.95f, 0.95f, 0.93f, 1); lay(block(77, 64, 3, 16, 1), 0.95f, 0.95f, 0.93f, 1); lay(block(88, 64, 3, 16, 1), 0.95f, 0.95f, 0.93f, 1); }
        else if (control == CONTROL_EAST) lay(fminf(to_line(72, 44, 52, 64), to_line(52, 64, 72, 84)) - 5, 0.95f, 0.95f, 0.93f, 1);
        else lay(disc(64, 64, 24), 0.8f, 0.8f, 0.79f, 1);
        return;
    }
    if (control >= CONTROL_UP && control <= CONTROL_RIGHT) { arrows(control); return; }
    if (control <= CONTROL_NORTH) {
        if (look == LOOK_PLAYSTATION) { dark_disc(); symbol(symbols[control]); }
        else if (look == LOOK_XBOX) { colour_disc(xbox[control]); float d = strokes() - thick; lay(d, black[0], black[1], black[2], 1); }
        else { dark_disc(); ink(white); }
        return;
    }
    if (control == CONTROL_START || control == CONTROL_SELECT) {
        if (look == LOOK_NINTENDO) { dark_disc(); ink(white); return; }
        if (look == LOOK_XBOX) dark_disc(); else dark_block(64, 34, 48, 26);
        if (control == CONTROL_START) for (int i = -1; i <= 1; i++) lay(block(64, 64 + i * 14, look == LOOK_XBOX ? 21 : 16, 3.4f, 2), white[0], white[1], white[2], 1);
        else if (look == LOOK_XBOX) { lay(fabsf(block(58, 57, 14, 12, 2)) - 2.6f, 1, 1, 1, 0.95f); lay(block(71, 71, 17, 15, 3), 0.05f, 0.05f, 0.055f, 1); lay(fabsf(block(71, 71, 14, 12, 2)) - 2.6f, 1, 1, 1, 0.95f); }
        else { lay(to_line(64, 50, 64, 64) - 3.4f, 1, 1, 1, 0.95f); lay(to_line(51, 56, 57, 67) - 3.4f, 1, 1, 1, 0.95f); lay(to_line(77, 56, 71, 67) - 3.4f, 1, 1, 1, 0.95f); }
        return;
    }
    if (control == CONTROL_L3 || control == CONTROL_R3) {       /* a stick, pressed in */
        dark_disc(); lay(fabsf(disc(64, 64, 38)) - 1.6f, 0.42f, 0.42f, 0.42f, 1); ink(white);
        return;
    }
    if (control == CONTROL_TOUCHPAD) { dark_block(64, 54, 36, 10); lay(disc(64, 64, 9), white[0], white[1], white[2], 1); return; }
    if (control == CONTROL_L2 || control == CONTROL_R2) {       /* a trigger: higher, and round on its outer side */
        float left = control == CONTROL_L2 ? 1 : -1, keep = px;
        float r = (px - 64) * left < 0 && py < 64 ? 30 : 9;
        dark_block(64, 52, 42, r); px = keep;
    } else dark_block(64, 53, 33, control >= CONTROL_P1 ? 16 : 9);
    ink(white);
}

static struct { int look, control; unsigned char* pixels; char key[12]; } *made;
static int count, room;

const unsigned char* button_picture(int look, int control, const char* key) {
    enum { N = BUTTON_SIDE };
    if (key == 0) key = "";
    for (int i = 0; i < count; i++) if (made[i].look == look && made[i].control == control && !strncmp(made[i].key, key, sizeof made->key - 1)) return made[i].pixels;
    if (count == room) made = realloc(made, (room = room * 2 + 32) * sizeof *made);
    unsigned char* to = malloc(N * N * 4);
    prepare(look, control, key);
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        px = x + 0.5f; py = y + 0.5f; memset(out, 0, sizeof out);
        dot(look, control);
        for (int c = 0; c < 4; c++) to[(y * N + x) * 4 + c] = (unsigned char)lroundf(255 * clamp(out[c]));
    }
    made[count].look = look; made[count].control = control; made[count].pixels = to;
    memset(made[count].key, 0, sizeof made->key); strncpy(made[count].key, key, sizeof made->key - 1);
    return made[count++].pixels;
}
