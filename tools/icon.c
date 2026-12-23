/* Cuts the pictures for the app's icon out of the title screen's video, from the player's own disc:
   icon VIDEO OUT KIND WIDTH HEIGHT [KIND WIDTH HEIGHT ...] writes the pictures one after the other, four bytes a pixel.
   KIND is back, middle or front (the layers for an Apple TV), title (these three as one), emblem (for small sizes)
   or mac or mac-emblem (the same, with the round corners and the margin of a Mac icon). tools/icon.py packs them. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/movie_file.h"

enum { W = 1593, H = 896, N = W * H };      /* where everything is measured: the PS2's video at 16:9 */
enum { LARGE = 142, FIRST = 300, LAST = 860 };       /* the picture with the large emblem; those with the finished screen */
typedef struct Picture { int w, h; float *color, *alpha; } Picture;       /* no alpha: covers everything */

static void* get(size_t n) { void* p = calloc(n, 1); if (!p) { fprintf(stderr, "icon: no memory\n"); exit(1); } return p; }
static float* floats(size_t n) { return get(n * sizeof(float)); }
static float limit(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static int inside(int v, int n) { return v < 0 ? 0 : v >= n ? n - 1 : v; }
static float smooth(float a, float b, float v) { float t = limit((v - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }

/* ---- resizing and blurring ---- */

static double lanczos(double x) { if (x == 0) return 1; if (fabs(x) >= 3) return 0; x *= M_PI; return 3 * sin(x) * sin(x / 3) / (x * x); }
/* one direction: n values of a line, step apart, from the part a..b of the source; beyond its edge the last value goes on */
static void line_weights(int from, int to, double a, double b, int* first, float** weights, int* count) {
    double scale = (b - a) / to, wide = scale > 1 ? scale : 1; int c = (int)ceil(3 * wide) * 2 + 1; *count = c; *weights = floats((size_t)to * c); (void)from;
    for (int i = 0; i < to; i++) {
        double middle = a + (i + .5) * scale, sum = 0; first[i] = (int)floor(middle - 3 * wide);
        for (int k = 0; k < c; k++) sum += (*weights)[i * c + k] = (float)lanczos((first[i] + k + .5 - middle) / wide);
        for (int k = 0; k < c; k++) (*weights)[i * c + k] /= (float)sum;
    }
}
static float* resize(const float* p, int w, int h, int parts, double x0, double y0, double x1, double y1, int tw, int th) {
    int *fx = get(tw * sizeof(int)), *fy = get(th * sizeof(int)), cx, cy; float *wx, *wy, *half = floats((size_t)tw * h * parts), *out = floats((size_t)tw * th * parts);
    line_weights(w, tw, x0, x1, fx, &wx, &cx); line_weights(h, th, y0, y1, fy, &wy, &cy);
    for (int y = 0; y < h; y++) for (int x = 0; x < tw; x++) for (int k = 0; k < cx; k++) {
        const float* s = p + ((size_t)y * w + inside(fx[x] + k, w)) * parts; float f = wx[x * cx + k];
        for (int c = 0; c < parts; c++) half[((size_t)y * tw + x) * parts + c] += s[c] * f;
    }
    for (int y = 0; y < th; y++) for (int k = 0; k < cy; k++) {
        const float* s = half + (size_t)inside(fy[y] + k, h) * tw * parts; float f = wy[y * cy + k], *o = out + (size_t)y * tw * parts;
        for (int i = 0; i < tw * parts; i++) o[i] += s[i] * f;
    }
    float top = parts == 1 ? 1 : 255; for (size_t i = 0; i < (size_t)tw * th * parts; i++) out[i] = limit(out[i], 0, top);
    free(fx); free(fy); free(wx); free(wy); free(half); return out;
}
static void box(const float* s, float* o, int n, int step, int r) {      /* the mean of 2r+1 neighbours */
    double sum = 0; for (int k = -r; k <= r; k++) sum += s[inside(k, n) * step];
    for (int i = 0; i < n; i++) { o[i * step] = (float)(sum / (2 * r + 1)); sum += s[inside(i + r + 1, n) * step] - s[inside(i - r, n) * step]; }
}
static float* blur(const float* p, int w, int h, int parts, double sigma) {      /* four box means come close to a bell curve */
    float *a = floats((size_t)w * h * parts), *b = floats((size_t)w * h * parts); memcpy(a, p, sizeof(float) * w * h * parts);
    double width = sqrt(12 * sigma * sigma / 4 + 1); int r = (int)((width - 1) / 2), more = (int)round((12 * sigma * sigma - 4 * ((2. * r + 1) * (2 * r + 1) - 1)) / (4 * (2. * r + 2) + 4) / 2);
    for (int pass = 0; pass < 4; pass++) {
        int q = r + (pass < more);
        for (int y = 0; y < h; y++) for (int c = 0; c < parts; c++) box(a + (size_t)y * w * parts + c, b + (size_t)y * w * parts + c, w, parts, q);
        for (int x = 0; x < w * parts; x++) box(b + x, a + x, h, w * parts, q);
    }
    free(b); return a;
}
/* what is around a hole, spread into it: first from close by, then from further away */
static float* fill(const float* p, const float* hole, const double* reach, int n) {
    float *kept = floats(N), *part = floats(N * 3), *in = floats(N * 3), *left = floats(N), *out = floats(N * 3), *last = 0;
    for (int i = 0; i < N; i++) { kept[i] = 1 - hole[i]; left[i] = 1; for (int c = 0; c < 3; c++) part[i * 3 + c] = p[i * 3 + c] * kept[i]; }
    for (int k = 0; k < n; k++) {
        float *w = blur(kept, W, H, 1, reach[k]), *q = blur(part, W, H, 3, reach[k]);
        for (int i = 0; i < N; i++) {
            float f = 1 / fmaxf(w[i], 1e-4f), t = limit(w[i] * 4, 0, 1) * left[i]; left[i] -= t;
            for (int c = 0; c < 3; c++) { q[i * 3 + c] *= f; in[i * 3 + c] += q[i * 3 + c] * t; }
        }
        free(w); free(last); last = q;
    }
    for (int i = 0; i < N; i++) for (int c = 0; c < 3; c++) out[i * 3 + c] = limit(part[i * 3 + c] + (in[i * 3 + c] + last[i * 3 + c] * left[i]) * hole[i], 0, 255);
    free(kept); free(part); free(in); free(left); free(last); return out;
}

/* ---- the video ---- */

typedef struct Fit { double sx, sy, tx, ty; } Fit;       /* from the video's pixels to ours */
static const Fit wide = {W / 640., 2, 0, 0}, narrow = {1.861, 2.244, 195, -0.9};       /* the GameCube's 640x400 shows the same film in another shape */

static void add(float* sum, const unsigned char* const planes[3], const int strides[2], int w, int h) {
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++, sum += 3) {
        float l = 1.164f * (planes[0][y * strides[0] + x] - 16), u = planes[1][y / 2 * strides[1] + x / 2] - 128.f, v = planes[2][y / 2 * strides[1] + x / 2] - 128.f;
        sum[0] += limit(l + 1.596f * v, 0, 255); sum[1] += limit(l - .392f * u - .813f * v, 0, 255); sum[2] += limit(l + 2.017f * u, 0, 255);
    }
}
static int by_size(const void* a, const void* b) { float x = *(const float*)a, y = *(const float*)b; return (x > y) - (x < y); }
/* The finished screen is a loop in which PRESS START blinks: the mean of the pictures where it is darkest, which also takes the video's noise away. */
static int read_video(const char* name, float** screen, float** large) {
    MovieFile* m = movie_open(name); const unsigned char* planes[3]; int strides[2], used = 0; if (!m) return 0;
    int w = movie_width(m), h = movie_height(m); const Fit f = h == 448 ? wide : narrow; float light[LAST], order[LAST - FIRST], *sum = floats((size_t)w * h * 3), *one = floats((size_t)w * h * 3);
    if (w != 640 || (h != 448 && h != 400)) return 0;
    int x0 = (int)((600 - f.tx) / f.sx), x1 = (int)((990 - f.tx) / f.sx), y0 = (int)((800 - f.ty) / f.sy), y1 = (int)((834 - f.ty) / f.sy);
    for (int i = 0; i < LAST; i++) {
        if (!movie_next(m, planes, strides)) return 0;
        if (i == LARGE) add(one, planes, strides, w, h);
        double s = 0; for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) s += planes[0][y * strides[0] + x];
        light[i] = (float)s; if (i >= FIRST) order[i - FIRST] = light[i];
    }
    qsort(order, LAST - FIRST, sizeof(float), by_size); float most = order[(LAST - FIRST) * 8 / 100];
    movie_rewind(m);
    for (int i = 0; i < LAST; i++) { if (!movie_next(m, planes, strides)) return 0; if (i >= FIRST && light[i] < most) { add(sum, planes, strides, w, h); used++; } }
    if (!used) return 0;
    for (int i = 0; i < w * h * 3; i++) sum[i] /= used;
    double a = -f.tx / f.sx, b = -f.ty / f.sy; *screen = resize(sum, w, h, 3, a, b, a + W / f.sx, b + H / f.sy, W, H); *large = resize(one, w, h, 3, a, b, a + W / f.sx, b + H / f.sy, W, H);
    free(sum); free(one); movie_close(m); return 1;
}

/* ---- cutting out ---- */

static float* disc(double cx, double cy, double r, double soft) {
    float* m = floats(N); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) m[y * W + x] = limit((float)((r - hypot(x - cx, y - cy)) / soft + .5), 0, 1); return m;
}
static float* area(int x0, int y0, int x1, int y1) { float* m = floats(N); for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) m[y * W + x] = 1; return m; }
static float* outline(const short (*p)[2], int n) {
    float* m = floats(N);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        int in = 0; for (int i = 0, j = n - 1; i < n; j = i++) if ((p[i][1] > y) != (p[j][1] > y) && x < (double)(p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0]) in = !in;
        m[y * W + x] = (float)in;
    }
    return m;
}
static float* softer(float* m, double sigma, float gain) { float* b = blur(m, W, H, 1, sigma); for (int i = 0; i < N; i++) b[i] = limit(b[i] * gain, 0, 1); free(m); return b; }
static void join(float* a, float* b) { for (int i = 0; i < N; i++) a[i] = fmaxf(a[i], b[i]); free(b); }
static float grey(const float* p) { return (p[0] + p[1] + p[2]) / 3; }

/* Where to cut around the figure in front of the emblem, down to the lower edge. The lettering in front of it stays with
   it: no picture of the video shows one without the other. */
static const short figure[][2] = {{585,480},{605,482},{612,520},{655,560},{710,592},{742,590},{745,560},{722,500},{735,498},{765,540},{782,528},{800,540},{822,490},{835,492},
    {822,560},{828,592},{860,592},{905,562},{945,520},{942,488},{962,482},{1010,530},{1100,575},{1190,690},{1265,840},{1265,896},{295,896},{300,830},{370,690},{470,570},{560,520}};

/* Above the video's upper edge: its mirror image, blurred so that no seam shows. At the other edges it is dark and goes on as it is. */
enum { ABOVE = 200 };
static Picture taller(float* color, float* alpha) {
    Picture p = {W, H + ABOVE, floats((size_t)W * (H + ABOVE) * 3), alpha ? floats((size_t)W * (H + ABOVE)) : 0};
    for (int y = 0; y < p.h; y++) {
        int from = y < ABOVE ? ABOVE - y : y - ABOVE; memcpy(p.color + (size_t)y * W * 3, color + (size_t)from * W * 3, W * 3 * sizeof(float));
        if (alpha) memcpy(p.alpha + (size_t)y * W, alpha + (size_t)(y < ABOVE ? 0 : from) * W, W * sizeof(float));
    }
    float* b = blur(p.color, W, ABOVE + 100, 3, 16);
    for (int y = 0; y < ABOVE + 100; y++) { float g = 1 - smooth(ABOVE - 5, ABOVE + 35, (float)y); for (int i = y * W * 3; i < (y + 1) * W * 3; i++) p.color[i] += (b[i] - p.color[i]) * g; }
    free(b); free(color); free(alpha); return p;
}
static void cut_title(float* screen, Picture out[3]) {
    static const double near[] = {8, 14, 30}, far[] = {6, 14, 30, 70, 160};
    float *press = softer(area(590, 797, 985, 838), 3, 1), *t = fill(screen, press, near, 3); free(press);
    float *front = softer(outline(figure, sizeof figure / sizeof *figure), 2.5, 1), *text = floats(N), *low = floats(N);
    for (int y = 622; y < 795; y++) for (int x = 355; x < 1230; x++) text[y * W + x] = grey(t + (y * W + x) * 3) > 95;
    join(front, softer(text, 4, 4));
    float *around = floats(N), *mark = area(1186, 616, 1240, 670), *hole = softer(disc(777, 336, 308, 3), 4, 1); memcpy(around, front, N * sizeof(float)); join(around, mark); join(hole, softer(around, 9, 2.5f));
    for (int i = 471 * W; i < N; i++) low[i] = front[i];
    out[0] = taller(fill(t, hole, far, 5), 0); out[1] = taller(fill(t, low, far, 5), disc(777, 336, 296, 3)); out[2] = taller(t, front); free(hole); free(low);
}
static void cut_emblem(float* large, Picture out[3]) {
    static const double far[] = {6, 14, 30, 70, 160};
    float *hole = softer(disc(770, 382, 388, 3), 4, 1), *rays = fill(large, hole, far, 5), *seen = floats(N); free(hole);
    for (int y = 0; y < 14; y++) memcpy(rays + y * W * 3, rays + 14 * W * 3, W * 3 * sizeof(float));
    for (int i = 0; i < N; i++) seen[i] = smooth(10, 60, grey(rays + i * 3));
    float* deep = blur(rays, W, H, 3, 60); for (int i = 0; i < N * 3; i++) deep[i] *= .6f;
    out[0] = taller(deep, 0); out[1] = taller(rays, seen); out[2] = taller(large, disc(770, 382, 377, 3));
}

/* ---- the pictures ---- */

/* a part of a layer around cx, cy and this high, at the size asked for, with its edges a little sharper */
static Picture place(const Picture* p, double cx, double cy, double high, int w, int h) {
    double x0 = cx - high * w / h / 2, y0 = cy - high / 2 + ABOVE; Picture o = {w, h, resize(p->color, p->w, p->h, 3, x0, y0, x0 + high * w / h, y0 + high, w, h), 0};
    if (p->alpha) o.alpha = resize(p->alpha, p->w, p->h, 1, x0, y0, x0 + high * w / h, y0 + high, w, h);
    float* b = blur(o.color, w, h, 3, 2.2); for (int i = 0; i < w * h * 3; i++) { float d = o.color[i] - b[i]; if (fabsf(d) > 2) o.color[i] = limit(o.color[i] + d * .7f, 0, 255); } free(b); return o;
}
static void over(Picture* a, const Picture* b) { for (int i = 0; i < a->w * a->h; i++) for (int c = 0; c < 3; c++) a->color[i * 3 + c] += (b->color[i * 3 + c] - a->color[i * 3 + c]) * b->alpha[i]; }
static Picture smaller(Picture p, int w, int h) {
    if (p.w == w && p.h == h) return p;
    Picture o = {w, h, resize(p.color, p.w, p.h, 3, 0, 0, p.w, p.h, w, h), p.alpha ? resize(p.alpha, p.w, p.h, 1, 0, 0, p.w, p.h, w, h) : 0}; free(p.color); free(p.alpha); return o;
}
static Picture mac(Picture p) {      /* Apple's shape: 824 of 1024, with round corners */
    Picture o = {1024, 1024, floats(1024 * 1024 * 3), floats(1024 * 1024)}, in = smaller(p, 824, 824);
    for (int y = 0; y < 1024; y++) for (int x = 0; x < 1024; x++) {
        memcpy(o.color + (y * 1024 + x) * 3, in.color + (inside(y - 100, 824) * 824 + inside(x - 100, 824)) * 3, 3 * sizeof(float));
        double r = 185, dx = fmax(fabs(x + .5 - 512) - (412 - r), 0), dy = fmax(fabs(y + .5 - 512) - (412 - r), 0); o.alpha[y * 1024 + x] = limit((float)(r - pow(pow(dx, 2.4) + pow(dy, 2.4), 1 / 2.4) + .5), 0, 1);
    }
    free(in.color); return o;
}
static Picture make(const char* kind, int w, int h, Picture title[3], Picture emblem[3]) {
    int square = w == h, bw = w, bh = h;
    if (square) bw = bh = 1024; else if (w * 3 == h * 5) { bw = 1280; bh = 768; }       /* smaller ones are made from these, so that all look alike */
    double high = square ? 930 : 880; int layer = !strcmp(kind, "back") ? 0 : !strcmp(kind, "middle") ? 1 : !strcmp(kind, "front") ? 2 : -1;
    static struct { char kind[16]; int w, h; Picture p; } drawn[8]; static int n;      /* the sizes of one kind are made from one picture */
    Picture p; int e = strstr(kind, "emblem") != 0, k = 0; while (k < n && (strcmp(drawn[k].kind, kind) || drawn[k].w != bw || drawn[k].h != bh)) k++;
    if (k < n) p = drawn[k].p;
    else {
        if (layer >= 0) p = place(&title[layer], 780, 425, high, bw, bh);
        else for (int i = 0; i < 3; i++) { Picture q = e ? place(&emblem[i], 770, 382, high, bw, bh) : place(&title[i], 780, 425, high, bw, bh); if (i) { over(&p, &q); free(q.color); free(q.alpha); } else p = q; }
        if (!strncmp(kind, "mac", 3)) p = mac(p);
        if (n < 8) { snprintf(drawn[n].kind, sizeof drawn[n].kind, "%s", kind); drawn[n].w = bw; drawn[n].h = bh; drawn[n++].p = p; }
    }
    Picture o = {w, h, floats((size_t)bw * bh * 3), p.alpha ? floats((size_t)bw * bh) : 0};
    memcpy(o.color, p.color, sizeof(float) * bw * bh * 3); if (p.alpha) memcpy(o.alpha, p.alpha, sizeof(float) * bw * bh);
    o.w = bw; o.h = bh; return smaller(o, w, h);
}

int main(int n, char** a) {
    float *screen, *large; Picture title[3], emblem[3]; FILE* f;
    if (n < 6 || (n - 3) % 3) { fprintf(stderr, "icon VIDEO OUT KIND WIDTH HEIGHT ...\n"); return 2; }
    if (!read_video(a[1], &screen, &large)) { fprintf(stderr, "icon: %s is not the title screen's video\n", a[1]); return 1; }
    cut_title(screen, title); cut_emblem(large, emblem);
    if (!(f = fopen(a[2], "wb"))) { perror(a[2]); return 1; }
    for (int i = 3; i < n; i += 3) {
        int w = atoi(a[i + 1]), h = atoi(a[i + 2]); Picture p = make(a[i], w, h, title, emblem); unsigned char* o = get((size_t)w * h * 4);
        for (int k = 0; k < w * h; k++) { for (int c = 0; c < 3; c++) o[k * 4 + c] = (unsigned char)(p.color[k * 3 + c] + .5f); o[k * 4 + 3] = p.alpha ? (unsigned char)(p.alpha[k] * 255 + .5f) : 255; }
        fwrite(o, 4, (size_t)w * h, f); free(o); free(p.color); free(p.alpha);
    }
    return fclose(f) != 0;
}
