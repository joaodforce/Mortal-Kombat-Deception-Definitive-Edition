/* Reads the discs' videos (.SFD): an MPEG program stream with MPEG-1 or MPEG-2 pictures and ADX sound. Written from the
   standards' descriptions (ISO 11172-2, 13818-2), for what these files use: whole progressive pictures, 4:2:0. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "movie_file.h"

typedef unsigned char Byte;
typedef struct Frame { Byte* plane[3]; } Frame;
/* One of the two parts of a file, read as it is needed. */
typedef struct Part { FILE* f; int mark; Byte* data; size_t size; int over; } Part;
struct MovieFile {
    Part picture, voice;
    const Byte* video; size_t video_size, at; int bit;      /* of the picture's part, what is in memory */
    int channels, factor[2], was[2][2]; size_t heard; unsigned int left; float step, between, window[2][4];       /* the sound */
    int width, height, wide, high;      /* in pixels, and in blocks of 16 */
    double rate;
    Byte intra[64], inter[64];
    int two, dc_bits, steep, other_codes;       /* what MPEG-2 adds */
    Frame frame[3]; int past, future, now;      /* the two kept pictures and the one being made */
    int waiting, ended;                 /* a kept picture not shown yet */
    int kind, reach[2][2], whole[2];    /* I, P, B; and how the vectors are stored, forward and backward, across and down */
    int dc[3], move[2][2], scale;
    short block[64];
};

/* ---- the code tables: bits as they are written, and what they mean ---- */

typedef struct Code { const char* bits; short value; } Code;
typedef struct Lookup { short value; Byte length; } Lookup;

#define RL(run, level) ((run) << 8 | (level))
enum { END = -2, ESCAPE = -3, STUFFING = -4 };
static const Code steps[] = {{"1",1},{"011",2},{"010",3},{"0011",4},{"0010",5},{"00011",6},{"00010",7},{"0000111",8},{"0000110",9},{"00001011",10},{"00001010",11},
    {"00001001",12},{"00001000",13},{"00000111",14},{"00000110",15},{"0000010111",16},{"0000010110",17},{"0000010101",18},{"0000010100",19},{"0000010011",20},
    {"0000010010",21},{"00000100011",22},{"00000100010",23},{"00000100001",24},{"00000100000",25},{"00000011111",26},{"00000011110",27},{"00000011101",28},
    {"00000011100",29},{"00000011011",30},{"00000011010",31},{"00000011001",32},{"00000011000",33},{"00000001000",ESCAPE},{"00000001111",STUFFING},{0,0}};
enum { INTRA = 1, PATTERN = 2, BACK = 4, FORWARD = 8, SCALE = 16 };
static const Code kinds_i[] = {{"1",INTRA},{"01",INTRA|SCALE},{0,0}};
static const Code kinds_p[] = {{"1",FORWARD|PATTERN},{"01",PATTERN},{"001",FORWARD},{"00011",INTRA},{"00010",FORWARD|PATTERN|SCALE},{"00001",PATTERN|SCALE},{"000001",INTRA|SCALE},{0,0}};
static const Code kinds_b[] = {{"10",FORWARD|BACK},{"11",FORWARD|BACK|PATTERN},{"010",BACK},{"011",BACK|PATTERN},{"0010",FORWARD},{"0011",FORWARD|PATTERN},{"00011",INTRA},
    {"00010",FORWARD|BACK|PATTERN|SCALE},{"000011",FORWARD|PATTERN|SCALE},{"000010",BACK|PATTERN|SCALE},{"000001",INTRA|SCALE},{0,0}};
static const Code moves[] = {{"1",0},{"01",1},{"001",2},{"0001",3},{"000011",4},{"0000101",5},{"0000100",6},{"0000011",7},{"000001011",8},{"000001010",9},{"000001001",10},
    {"0000010001",11},{"0000010000",12},{"0000001111",13},{"0000001110",14},{"0000001101",15},{"0000001100",16},{0,0}};
static const Code patterns[] = {{"111",60},{"1101",4},{"1100",8},{"1011",16},{"1010",32},{"10011",12},{"10010",48},{"10001",20},{"10000",40},{"01111",28},{"01110",44},
    {"01101",52},{"01100",56},{"01011",1},{"01010",61},{"01001",2},{"01000",62},{"001111",24},{"001110",36},{"001101",3},{"001100",63},{"0010111",5},{"0010110",9},
    {"0010101",17},{"0010100",33},{"0010011",6},{"0010010",10},{"0010001",18},{"0010000",34},{"00011111",7},{"00011110",11},{"00011101",19},{"00011100",35},{"00011011",13},
    {"00011010",49},{"00011001",21},{"00011000",41},{"00010111",14},{"00010110",50},{"00010101",22},{"00010100",42},{"00010011",15},{"00010010",51},{"00010001",23},
    {"00010000",43},{"00001111",25},{"00001110",37},{"00001101",26},{"00001100",38},{"00001011",29},{"00001010",45},{"00001001",53},{"00001000",57},{"00000111",30},
    {"00000110",46},{"00000101",54},{"00000100",58},{"000000111",31},{"000000110",47},{"000000101",55},{"000000100",59},{"000000011",27},{"000000010",39},{"000000001",0},{0,0}};
static const Code bright_sizes[] = {{"100",0},{"00",1},{"01",2},{"101",3},{"110",4},{"1110",5},{"11110",6},{"111110",7},{"1111110",8},{"11111110",9},{"111111110",10},{"111111111",11},{0,0}};
static const Code colour_sizes[] = {{"00",0},{"01",1},{"10",2},{"110",3},{"1110",4},{"11110",5},{"111110",6},{"1111110",7},{"11111110",8},{"111111110",9},{"1111111110",10},{"1111111111",11},{0,0}};
/* how many zeros come before a value, and its size; a sign bit follows */
static const Code coefficients[] = {{"10",END},{"11",RL(0,1)},{"011",RL(1,1)},{"0100",RL(0,2)},{"0101",RL(2,1)},{"00101",RL(0,3)},{"00111",RL(3,1)},{"00110",RL(4,1)},{"000110",RL(1,2)},
    {"000111",RL(5,1)},{"000101",RL(6,1)},{"000100",RL(7,1)},{"0000110",RL(0,4)},{"0000100",RL(2,2)},{"0000111",RL(8,1)},{"0000101",RL(9,1)},{"000001",ESCAPE},
    {"00100110",RL(0,5)},{"00100001",RL(0,6)},{"00100101",RL(1,3)},{"00100100",RL(3,2)},{"00100111",RL(10,1)},{"00100011",RL(11,1)},{"00100010",RL(12,1)},{"00100000",RL(13,1)},
    {"0000001010",RL(0,7)},{"0000001100",RL(1,4)},{"0000001011",RL(2,3)},{"0000001111",RL(4,2)},{"0000001001",RL(5,2)},{"0000001110",RL(14,1)},{"0000001101",RL(15,1)},
    {"0000001000",RL(16,1)},{0,0}};
static const Code other_coefficients[] = {{"0110",END},{"10",RL(0,1)},{"010",RL(1,1)},{"110",RL(0,2)},{"00101",RL(2,1)},{"0111",RL(0,3)},{"00111",RL(3,1)},{"000110",RL(4,1)},{"00110",RL(1,2)},
    {"000111",RL(5,1)},{"0000110",RL(6,1)},{"0000100",RL(7,1)},{"11100",RL(0,4)},{"0000111",RL(2,2)},{"0000101",RL(8,1)},{"1111000",RL(9,1)},{"000001",ESCAPE},
    {"11101",RL(0,5)},{"000101",RL(0,6)},{"1111001",RL(1,3)},{"00100110",RL(3,2)},{"1111010",RL(10,1)},{"00100001",RL(11,1)},{"00100101",RL(12,1)},{"00100100",RL(13,1)},
    {"000100",RL(0,7)},{"00100111",RL(1,4)},{"11111100",RL(2,3)},{"11111101",RL(4,2)},{"000000100",RL(5,2)},{"000000101",RL(14,1)},{"000000111",RL(15,1)},{"0000001101",RL(16,1)},
    {"1111011",RL(0,8)},{"1111100",RL(0,9)},{"00100011",RL(0,10)},{"00100010",RL(0,11)},{"00100000",RL(1,5)},{"0000001100",RL(2,4)},{"11111010",RL(0,12)},{"11111011",RL(0,13)},
    {"11111110",RL(0,14)},{"11111111",RL(0,15)},{0,0}};
/* the long ones, the same in both but for the few that the second has shorter: 12 bits from 0000 0001, 13 from 0000 0000 1 and so on */
static const short twelve[16] = {RL(0,11),RL(8,2),RL(4,3),RL(0,10),RL(2,4),RL(7,2),RL(21,1),RL(20,1),RL(0,9),RL(19,1),RL(18,1),RL(1,5),RL(3,3),RL(0,8),RL(6,2),RL(17,1)};
static const short thirteen[16] = {RL(10,2),RL(9,2),RL(5,3),RL(3,4),RL(2,5),RL(1,7),RL(1,6),RL(0,15),RL(0,14),RL(0,13),RL(0,12),RL(26,1),RL(25,1),RL(24,1),RL(23,1),RL(22,1)};
static const short sixteen[16] = {RL(1,18),RL(1,17),RL(1,16),RL(1,15),RL(6,3),RL(16,2),RL(15,2),RL(14,2),RL(13,2),RL(12,2),RL(11,2),RL(31,1),RL(30,1),RL(29,1),RL(28,1),RL(27,1)};

static Lookup step_of[1 << 11], kind_of[4][1 << 6], move_of[1 << 10], pattern_of[1 << 9], size_of[2][1 << 10], value_of[2][1 << 16];

static void spread(Lookup* t, int bits, unsigned int code, int length, short value) {
    unsigned int n = 1u << (bits - length), first = code << (bits - length);
    for (unsigned int i = 0; i < n; i++) { t[first + i].value = value; t[first + i].length = length; }
}
static void fill(Lookup* t, int bits, const Code* c) {
    for (; c->bits; c++) { unsigned int code = 0; for (const char* b = c->bits; *b; b++) code = code << 1 | (*b == '1'); spread(t, bits, code, (int)strlen(c->bits), c->value); }
}
static void tables(void) {
    static int done;
    if (done++) return;
    fill(step_of, 11, steps); fill(kind_of[1], 6, kinds_i); fill(kind_of[2], 6, kinds_p); fill(kind_of[3], 6, kinds_b);
    fill(move_of, 10, moves); fill(pattern_of, 9, patterns); fill(size_of[0], 10, bright_sizes); fill(size_of[1], 10, colour_sizes);
    for (int t = 0; t < 2; t++) {
        for (int i = 0; i < 16; i++) {
            spread(value_of[t], 16, 16 + i, 12, twelve[i]);
            spread(value_of[t], 16, 16 + i, 13, thirteen[i]);
            spread(value_of[t], 16, 16 + i, 14, RL(0, 31 - i));
            spread(value_of[t], 16, 16 + i, 15, i < 9 ? RL(0, 40 - i) : RL(1, 23 - i));
            spread(value_of[t], 16, 16 + i, 16, sixteen[i]);
        }
        fill(value_of[t], 16, t ? other_coefficients : coefficients);
    }
}

/* ---- bits ---- */

static unsigned int peek(const MovieFile* m, int n) {
    const Byte* p = m->video + m->at;       /* the buffer ends in spare zeros */
    unsigned int v = (unsigned int)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
    v = v << m->bit | (m->bit ? p[4] >> (8 - m->bit) : 0);
    return v >> (32 - n);
}
static void skip(MovieFile* m, int n) { m->bit += n; m->at += m->bit >> 3; m->bit &= 7; if (m->at > m->video_size) { m->at = m->video_size; m->bit = 0; } }
static unsigned int get(MovieFile* m, int n) { unsigned int v = peek(m, n); skip(m, n); return v; }
static int decode(MovieFile* m, const Lookup* t, int bits) { Lookup l = t[peek(m, bits)]; if (l.length == 0) return -1; skip(m, l.length); return l.value; }

/* to the next 00 00 01; returns the byte after it, or -1 */
static int next_mark(MovieFile* m) {
    size_t i = m->at + (m->bit > 0);
    for (; i + 3 < m->video_size; i++) if (m->video[i] == 0 && m->video[i + 1] == 0 && m->video[i + 2] == 1) { m->at = i + 4; m->bit = 0; return m->video[i + 3]; }
    m->at = m->video_size; m->bit = 0;
    return -1;
}

/* ---- blocks ---- */

static const Byte zigzag[64] = {0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
static const Byte usual_intra[64] = {8,16,19,22,26,27,29,34,16,16,22,24,27,29,34,37,19,22,26,27,29,34,34,38,22,22,26,27,29,34,37,40,22,26,27,29,32,35,40,48,26,27,29,32,35,40,48,58,26,27,29,34,38,46,56,69,27,29,35,38,46,56,69,83};
static const Byte steep_scale[32] = {0,1,2,3,4,5,6,7,8,10,12,14,16,18,20,22,24,28,32,36,40,44,48,52,56,64,72,80,88,96,104,112};

static float wave[8][8];
static void inverse(const short* in, int* out) {
    float half[64];
    if (wave[0][0] == 0) for (int u = 0; u < 8; u++) for (int x = 0; x < 8; x++) wave[u][x] = (float)((u ? 0.5 : sqrt(0.125)) * cos((2 * x + 1) * u * 3.14159265358979 / 16));
    for (int y = 0; y < 8; y++) {
        const short* r = in + y * 8; float *h = half + y * 8, even[4], odd[4];
        if (!(r[1] | r[2] | r[3] | r[4] | r[5] | r[6] | r[7])) { for (int x = 0; x < 8; x++) h[x] = r[0] * wave[0][0]; continue; }
        for (int x = 0; x < 4; x++) {
            even[x] = r[0] * wave[0][x] + r[2] * wave[2][x] + r[4] * wave[4][x] + r[6] * wave[6][x];
            odd[x] = r[1] * wave[1][x] + r[3] * wave[3][x] + r[5] * wave[5][x] + r[7] * wave[7][x];
        }
        for (int x = 0; x < 4; x++) { h[x] = even[x] + odd[x]; h[7 - x] = even[x] - odd[x]; }
    }
    for (int x = 0; x < 4; x++) for (int c = 0; c < 8; c++) {
        const float* h = half + c;
        float even = h[0] * wave[0][x] + h[16] * wave[2][x] + h[32] * wave[4][x] + h[48] * wave[6][x];
        float odd = h[8] * wave[1][x] + h[24] * wave[3][x] + h[40] * wave[5][x] + h[56] * wave[7][x];
        out[x * 8 + c] = (int)lrintf(even + odd); out[(7 - x) * 8 + c] = (int)lrintf(even - odd);
    }
}

static int clip(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

static int read_block(MovieFile* m, int which, int intra, Byte* to, int stride) {
    const Byte* weights = intra ? m->intra : m->inter;
    const Lookup* values = value_of[intra && m->other_codes];
    int n = 0, sum = 0, out[64];
    memset(m->block, 0, sizeof m->block);
    if (intra) {
        int part = which < 4 ? 0 : which - 3, size = decode(m, size_of[part > 0], 10);
        if (size < 0) return 0;
        if (size) { int v = get(m, size); m->dc[part] += v < 1 << (size - 1) ? v - (1 << size) + 1 : v; }
        m->block[0] = m->dc[part] * (8 >> m->dc_bits); sum = m->block[0]; n = 1;
    }
    for (;;) {
        int run, level, sign, v;
        if (n == 0 && peek(m, 1)) { sign = get(m, 2) & 1; run = 0; level = 1; }        /* the very first has a shorter code */
        else {
            v = decode(m, values, 16);
            if (v == END) break;
            if (v == -1) return 0;
            if (v == ESCAPE) {
                run = get(m, 6);
                if (m->two) { level = get(m, 12); if (level > 2047) level -= 4096; }
                else { level = get(m, 8); if (level == 0) level = get(m, 8); else if (level == 128) level = (int)get(m, 8) - 256; else if (level > 128) level -= 256; }
                sign = level < 0; if (sign) level = -level;
            } else { run = v >> 8; level = v & 255; sign = get(m, 1); }
        }
        n += run;
        if (n > 63) return 0;
        int at = zigzag[n++];
        v = (2 * level + !intra) * m->scale * weights[at] / 32;
        if (!m->two && v && !(v & 1)) v--;
        v = clip(sign ? -v : v, -2048, 2047);
        m->block[at] = v; sum += v;
    }
    if (m->two && !(sum & 1)) m->block[63] ^= 1;
    inverse(m->block, out);
    for (int y = 0; y < 8; y++, to += stride) for (int x = 0; x < 8; x++) to[x] = clip(out[y * 8 + x] + (intra ? 0 : to[x]), 0, 255);
    return 1;
}

/* ---- movement ---- */

static void read_move(MovieFile* m, int way) {
    for (int axis = 0; axis < 2; axis++) {
        int code = decode(m, move_of, 10), more = m->reach[way][axis] - 1, range = 16 << more, d = 0;
        if (code < 0) code = 0;
        if (code) { int sign = get(m, 1); d = ((code - 1) << more) + (more ? (int)get(m, more) : 0) + 1; if (sign) d = -d; }
        d += m->move[way][axis];
        if (d < -range) d += 2 * range; else if (d >= range) d -= 2 * range;
        m->move[way][axis] = d;
    }
}

static void fetch(const Byte* from, int width, int height, int x, int y, int mx, int my, Byte* to, int size, int stride, int mix) {
    Byte edge[17 * 17];
    int ax = x + (mx >> 1), ay = y + (my >> 1), hx = mx & 1, hy = my & 1, across = width;
    const Byte* p = from + ay * width + ax;
    if (ax < 0 || ay < 0 || ax + size + hx > width || ay + size + hy > height) {
        for (int j = 0; j <= size; j++) for (int i = 0; i <= size; i++) edge[j * 17 + i] = from[clip(ay + j, 0, height - 1) * width + clip(ax + i, 0, width - 1)];
        p = edge; across = 17;
    }
    for (int j = 0; j < size; j++, p += across, to += stride) for (int i = 0; i < size; i++) {
        int v = hx && hy ? (p[i] + p[i + 1] + p[i + across] + p[i + across + 1] + 2) >> 2 : hx ? (p[i] + p[i + 1] + 1) >> 1 : hy ? (p[i] + p[i + across] + 1) >> 1 : p[i];
        to[i] = mix ? (to[i] + v + 1) >> 1 : v;
    }
}

static void predict(MovieFile* m, int place, int ways) {
    int bx = place % m->wide * 16, by = place / m->wide * 16, w = m->wide * 16, h = m->high * 16, mix = 0;
    Frame* to = &m->frame[m->now];
    for (int way = 0; way < 2; way++) {
        if (!(ways & (way ? BACK : FORWARD))) continue;
        const Frame* from = &m->frame[way ? m->future : m->past];
        int mx = m->move[way][0] * (1 + m->whole[way]), my = m->move[way][1] * (1 + m->whole[way]);
        fetch(from->plane[0], w, h, bx, by, mx, my, to->plane[0] + by * w + bx, 16, w, mix);
        for (int c = 1; c < 3; c++) fetch(from->plane[c], w / 2, h / 2, bx / 2, by / 2, mx / 2, my / 2, to->plane[c] + by / 2 * (w / 2) + bx / 2, 8, w / 2, mix);
        mix = 1;
    }
}

/* ---- the file ---- */

enum { AHEAD = 1 << 20 };
static void begin_part(Part* p) { rewind(p->f); p->size = 0; p->over = 0; }

/* Drops what has been used and reads on until there is twice AHEAD, or the end. */
static void read_more(Part* p, size_t used) {
    memmove(p->data, p->data + used, p->size - used); p->size -= used;
    while (!p->over && p->size < 2 * AHEAD) {
        Byte h[6], pack[65536];
        size_t length, k = 0;
        if (fread(h, 1, 4, p->f) != 4 || h[0] || h[1] || h[2] != 1 || h[3] < 0xBA) { p->over = 1; break; }     /* B9 is the end */
        if (h[3] == 0xBA) { if (fseek(p->f, 8, SEEK_CUR)) p->over = 1; continue; }
        if (fread(h + 4, 1, 2, p->f) != 2) { p->over = 1; break; }
        length = h[4] << 8 | h[5];
        if (h[3] != p->mark) { if (fseek(p->f, (long)length, SEEK_CUR)) p->over = 1; continue; }
        length = fread(pack, 1, length, p->f);
        while (k < length && pack[k] == 0xFF) k++;
        if (k < length && pack[k] >> 6 == 1) k += 2;
        if (k < length) k += pack[k] >> 4 == 2 ? 5 : pack[k] >> 4 == 3 ? 10 : 1;
        if (k < length) { memcpy(p->data + p->size, pack + k, length - k); p->size += length - k; }
    }
    memset(p->data + p->size, 0, 16);
}

static void begin_sound(MovieFile* m) {
    const Byte* s = m->voice.data;
    begin_part(&m->voice); read_more(&m->voice, 0);
    m->channels = 0; m->left = 0; memset(m->was, 0, sizeof m->was);
    if (m->voice.size < 32 || s[0] != 0x80 || s[1] != 0 || s[4] != 3 || s[5] != 18 || s[6] != 4 || s[7] < 1 || s[7] > 2) return;
    int cut = s[16] << 8 | s[17], rate = s[8] << 24 | s[9] << 16 | s[10] << 8 | s[11];
    if (rate < 8000 || rate > 48000) return;
    m->step = rate / 48000.0f; m->between = 0; memset(m->window, 0, sizeof m->window);
    double a = sqrt(2) - cos(2 * 3.14159265358979 * cut / rate), b = sqrt(2) - 1, c = (a - sqrt((a + b) * (a - b))) / b;
    m->channels = s[7]; m->heard = (s[2] << 8 | s[3]) + 4;
    m->left = (unsigned int)s[12] << 24 | s[13] << 16 | s[14] << 8 | s[15];
    m->factor[0] = (int)floor(c * 2 * 4096); m->factor[1] = (int)floor(-c * c * 4096);
}

/* ---- pictures ---- */

static void set_scale(MovieFile* m) { int code = get(m, 5); m->scale = m->steep ? steep_scale[code] : 2 * code; }
static void forget_moves(MovieFile* m) { memset(m->move, 0, sizeof m->move); }
static void forget_dc(MovieFile* m) { m->dc[0] = m->dc[1] = m->dc[2] = 128 << m->dc_bits; }

static void read_slice(MovieFile* m, int row) {
    int place = (row - 1) * m->wide - 1, first = 1, before = FORWARD;
    set_scale(m);
    while (get(m, 1)) skip(m, 8);
    forget_dc(m); forget_moves(m);
    while (peek(m, 23) != 0 && m->at < m->video_size) {
        int step = 0, s, kind, pattern = 0;
        while ((s = decode(m, step_of, 11)) == ESCAPE || s == STUFFING) if (s == ESCAPE) step += 33;
        if (s < 1) return;
        step += s;
        if (place + step >= m->wide * m->high) return;
        if (!first) for (; step > 1; step--) {      /* those left out go on as before, or stay as they were */
            place++;
            forget_dc(m);
            if (m->kind == 2) { forget_moves(m); before = FORWARD; }
            predict(m, place, before & (FORWARD | BACK));
        }
        place += step; first = 0;
        kind = decode(m, kind_of[m->kind], 6);
        if (kind < 0) return;
        if (kind & SCALE) set_scale(m);
        if (kind & INTRA) { forget_moves(m); pattern = 63; }
        else {
            forget_dc(m);
            if (m->kind == 2 && !(kind & FORWARD)) forget_moves(m);
            if (kind & FORWARD) read_move(m, 0);
            if (kind & BACK) read_move(m, 1);
            predict(m, place, m->kind == 2 ? FORWARD : kind);
            if (kind & PATTERN) { pattern = decode(m, pattern_of, 9); if (pattern < 0) return; }
        }
        before = kind;
        int w = m->wide * 16, bx = place % m->wide * 16, by = place / m->wide * 16;
        Frame* to = &m->frame[m->now];
        for (int b = 0; b < 6; b++) if (pattern >> (5 - b) & 1) {
            int fine = b < 4 ? read_block(m, b, kind & INTRA, to->plane[0] + (by + (b >> 1) * 8) * w + bx + (b & 1) * 8, w)
                             : read_block(m, b, kind & INTRA, to->plane[b - 3] + by / 2 * (w / 2) + bx / 2, w / 2);
            if (!fine) return;
        }
    }
}

static void read_sequence(MovieFile* m) {
    static const double rates[16] = {30, 24000 / 1001.0, 24, 25, 30000 / 1001.0, 30, 50, 60000 / 1001.0, 60, 30, 30, 30, 30, 30, 30, 30};
    int w = get(m, 12), h = get(m, 12);
    skip(m, 4); m->rate = rates[get(m, 4)]; skip(m, 18 + 1 + 10 + 1);
    memcpy(m->intra, usual_intra, 64); memset(m->inter, 16, 64);
    if (get(m, 1)) for (int i = 0; i < 64; i++) m->intra[zigzag[i]] = get(m, 8);
    if (get(m, 1)) for (int i = 0; i < 64; i++) m->inter[zigzag[i]] = get(m, 8);
    m->two = m->dc_bits = m->steep = m->other_codes = 0;
    if (m->frame[0].plane[0] || w == 0 || h == 0) return;
    m->width = w; m->height = h; m->wide = (w + 15) / 16; m->high = (h + 15) / 16;
    for (int i = 0; i < 3; i++) for (int c = 0; c < 3; c++) m->frame[i].plane[c] = calloc(m->wide * m->high, c ? 64 : 256);
}

static void read_extension(MovieFile* m) {
    int which = get(m, 4);
    if (which == 1) m->two = 1;
    else if (which == 8) {
        for (int way = 0; way < 2; way++) {
            for (int axis = 0; axis < 2; axis++) { int r = get(m, 4); m->reach[way][axis] = r < 1 || r > 9 ? 1 : r; }
            m->whole[way] = 0;
        }
        m->dc_bits = get(m, 2); skip(m, 2 + 3);     /* whole pictures only: the rest is not looked at */
        m->steep = get(m, 1); m->other_codes = get(m, 1);
    }
}

/* Reads one picture; false at the end. */
/* The GameCube's full-screen videos are MPEG-1, but with finer base colours than that allows. A note by the encoder tells:
   a name, how long its value is in eight digits, and the value, in digits too. */
static void read_note(MovieFile* m) {
    static const char name[] = "IDCPREC\0" "00000008" "0000000";
    const Byte* p = m->video + m->at;
    size_t left = m->video_size - m->at, n = sizeof name - 1;
    for (size_t i = 0; i + n < left && i < 256 && !(p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 1); i++)
        if (!memcmp(p + i, name, n) && p[i + n] >= '0' && p[i + n] <= '3') { m->dc_bits = p[i + n] - '0'; return; }
}

static int read_picture(MovieFile* m) {
    int mark, started = 0;
    if (m->video_size - m->at < AHEAD) {        /* no picture is as large as this */
        read_more(&m->picture, m->at);
        m->at = 0; m->video = m->picture.data; m->video_size = m->picture.size;
    }
    for (;;) {
        size_t at = m->at; int bit = m->bit;
        mark = next_mark(m);
        if (started && (mark < 1 || mark > 0xAF) && mark != 0xB5 && mark != 0xB2) { if (mark >= 0) { m->at = at; m->bit = bit; } return 1; }
        if (mark < 0) return 0;
        if (mark == 0xB3) read_sequence(m);
        else if (mark == 0xB5) read_extension(m);
        else if (mark == 0xB2) read_note(m);
        else if (mark == 0) {
            skip(m, 10); m->kind = get(m, 3); skip(m, 16);
            for (int way = 0; way < m->kind - 1 && way < 2; way++) { m->whole[way] = get(m, 1); int r = get(m, 3); m->reach[way][0] = m->reach[way][1] = r ? r : 1; }
            if (m->kind < 1 || m->kind > 3 || m->frame[0].plane[0] == 0) return 0;
            if (m->kind != 3) { int old = m->past; m->past = m->future; m->now = m->future = old; }     /* the older of the two makes room */
            else m->now = 3 - m->past - m->future;
            started = 1;
        } else if (mark >= 1 && mark <= 0xAF && started && mark <= m->high) read_slice(m, mark);
    }
}

void movie_rewind(MovieFile* m) {
    m->at = 0; m->bit = 0; m->video_size = 0; begin_part(&m->picture);
    m->past = 0; m->future = 1; m->now = 2; m->waiting = m->ended = 0;
    begin_sound(m);
}

int movie_next(MovieFile* m, const Byte* planes[3], int strides[2]) {
    int show = -1;
    while (show < 0) {
        if (m->ended) return 0;
        if (!read_picture(m)) { m->ended = 1; if (!m->waiting) return 0; show = m->future; }
        else if (m->kind == 3) show = m->now;
        else { if (m->waiting) show = m->past; m->waiting = 1; }        /* a kept picture is shown once the next kept one is there */
    }
    for (int c = 0; c < 3; c++) planes[c] = m->frame[show].plane[c];
    strides[0] = m->wide * 16; strides[1] = m->wide * 8;
    return 1;
}

int movie_width(const MovieFile* m) { return m->width; }
int movie_height(const MovieFile* m) { return m->height; }
double movie_rate(const MovieFile* m) { return m->rate; }

int movie_has_sound(const MovieFile* m) { return m->channels > 0; }

/* 32 pairs at the video's own rate become up to MOVIE_SOUND at 48000 a second. All but the GameCube's opening are that already. */
static int to_48000(MovieFile* m, const short* in, int n, short* out) {
    int made = 0;
    if (m->step == 1) { memcpy(out, in, n * 2 * sizeof *out); return n; }
    for (int i = 0; i < n; i++) {
        for (int c = 0; c < 2; c++) { memmove(m->window[c], m->window[c] + 1, 3 * sizeof(float)); m->window[c][3] = in[i * 2 + c]; }
        for (; m->between < 1; m->between += m->step, made++) for (int c = 0; c < 2; c++) {
            const float* w = m->window[c]; float t = m->between;
            out[made * 2 + c] = clip((int)lrintf(w[1] + 0.5f * t * (w[2] - w[0] + t * (2 * w[0] - 5 * w[1] + 4 * w[2] - w[3] + t * (3 * (w[1] - w[2]) + w[3] - w[0])))), -32768, 32767);
        }
        m->between -= 1;
    }
    return made;
}

int movie_sound(MovieFile* m, short* pairs) {
    short out[64];
    if (m->left == 0 || m->channels == 0) return 0;
    if (m->voice.size - m->heard < 64) { read_more(&m->voice, m->heard); m->heard = 0; }
    if (m->voice.size - m->heard < (size_t)18 * m->channels) { m->left = 0; return 0; }
    for (int ch = 0; ch < m->channels; ch++, m->heard += 18) {
        const Byte* s = m->voice.data + m->heard;
        int scale = (s[0] << 8 | s[1]) + 1, *was = m->was[ch];
        if (s[0] & 0x80) { m->left = 0; return 0; }
        for (int i = 0; i < 32; i++) {
            int v = s[2 + i / 2] >> (i & 1 ? 0 : 4) & 15;
            v = (v > 7 ? v - 16 : v) * scale + ((m->factor[0] * was[0] + m->factor[1] * was[1]) >> 12);
            v = clip(v, -32768, 32767); was[1] = was[0]; was[0] = v;
            out[i * 2 + ch] = v; if (m->channels == 1) out[i * 2 + 1] = v;
        }
    }
    int n = m->left < 32 ? (int)m->left : 32;
    m->left -= n;
    return to_48000(m, out, n, pairs);
}

MovieFile* movie_open(const char* path) {
    MovieFile* m = calloc(1, sizeof *m);
    if (m == 0) return 0;
    for (int i = 0; i < 2; i++) {
        Part* p = i ? &m->voice : &m->picture;
        p->mark = i ? 0xC0 : 0xE0;
        p->f = fopen(path, "rb");
        p->data = malloc(2 * AHEAD + 65536 + 16);
        if (p->f == 0 || p->data == 0) { movie_close(m); return 0; }
    }
    tables();
    movie_rewind(m);
    read_more(&m->picture, 0);
    m->video = m->picture.data; m->video_size = m->picture.size;
    for (int mark; m->width == 0;) { mark = next_mark(m); if (mark == 0xB3) read_sequence(m); if (mark < 0 || (mark == 0xB3 && m->width == 0)) { movie_close(m); return 0; } }
    movie_rewind(m);
    return m;
}

void movie_close(MovieFile* m) {
    if (m == 0) return;
    for (int i = 0; i < 3; i++) for (int c = 0; c < 3; c++) free(m->frame[i].plane[c]);
    for (int i = 0; i < 2; i++) { Part* p = i ? &m->voice : &m->picture; if (p->f) fclose(p->f); free(p->data); }
    free(m);
}
