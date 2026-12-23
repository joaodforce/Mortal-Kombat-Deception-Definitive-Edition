/* The HDR setup: two pages that come up when HDR is turned on in the Video options, over whatever the menu shows. The first
   asks how bright the screen gets, where nobody else can tell (an Apple TV); the second how bright light shines. While they
   are up, the game gets no buttons. What is chosen goes into the settings, which the Video page then saves or gives back. */
#include "game/settings.h"
#include "platform/display_metrics.h"
#include "runtime/fonts.h"
#include "scene.h"
#include <math.h>
#include <string.h>

extern void sprite_add(int which, const RwTexture* texture, int from, int to, const SpriteVertex corners[4]);
static const float rooms[] = {1.25f, 1.5f, 1.75f, 2, 2.5f, 3, 3.5f, 4, 4.5f, 5, 6, 7, 8, 10, 12}, glows[] = {0.5f, 1, 1.5f, 2.5f, 4, 6, 9};
enum { ROOMS = sizeof rooms / sizeof *rooms, GLOWS = sizeof glows / sizeof *glows, ROOM_AT = 9, GLOW_AT = 13, USUAL_ROOM = 7, USUAL_GLOW = 2 };
static int page, kept, before, waiting, closing;       /* page: 0 for none, 1 and 2; closing: the press that closed it is still down */

static int setting(int at, int mask, int usual) { int v = game_settings.extras >> at & mask; return v ? v - 1 : usual; }       /* 0: nobody chose yet */
static int room(void) { return setting(ROOM_AT, 15, USUAL_ROOM); }
static int glow(void) { return setting(GLOW_AT, 7, USUAL_GLOW); }
static void set(int at, int mask, int v) { game_settings.extras = (game_settings.extras & ~(mask << at)) | (v + 1) << at; }
float hdr_room(void) { return rooms[room()]; }
float hdr_glow(void) { return game_settings.extras & EXTRA_HDR ? glows[glow()] : 0; }

void hdr_setup_open(void) { page = renderer_knows_room() ? 2 : 1; kept = game_settings.extras | EXTRA_HDR; before = ~0; waiting = 0; }

/* Every tick: takes the buttons while a page is up. */
unsigned int hdr_setup(unsigned int held) {
    if (closing && held == 0) closing = 0;
    if (page == 0) return closing ? 0 : held;
    unsigned int pressed = held & ~before;
    before = held;
    if (!(game_settings.extras & EXTRA_HDR)) page = 0;
    else if (!renderer_bright()) { if (++waiting > 30) page = 0; return 0; }       /* this screen has no HDR after all */
    int way = (pressed & PAD_RIGHT) ? 1 : (pressed & PAD_LEFT) ? -1 : 0;
    if (page == 1 && way) { int v = room() + way; if (v >= 0 && v < ROOMS) set(ROOM_AT, 15, v); }
    if (page == 2 && way) { int v = glow() + way; if (v >= 0 && v < GLOWS) set(GLOW_AT, 7, v); }
    if (pressed & (PAD_2 | PAD_START)) { game_settings.extras = kept; page = 0; }
    else if (pressed & PAD_3) page = page == 1 ? 2 : 0;
    closing = page == 0;
    return 0;
}

static void corner(SpriteVertex* v, float x, float y, int r, int g, int b) {
    memset(v, 0, sizeof *v);
    v->pos[0] = (x + (screen_width - 640) / 2) / screen_width; v->pos[1] = y / screen_height;
    v->color[0] = r; v->color[1] = g; v->color[2] = b; v->color[3] = 255;
}
static void box(float l, float t, float r, float b, int shade) {
    SpriteVertex v[4];
    corner(&v[0], l, b, shade, shade, shade); corner(&v[1], l, t, shade, shade, shade); corner(&v[2], r, t, shade, shade, shade); corner(&v[3], r, b, shade, shade, shade);
    sprite_add(1, 0, 5, 6, v);
}
/* light as the game makes it: added, strongest in the middle */
static void light(float x, float y, float size, int r, int g, int b) {
    enum { SIDES = 24 };
    for (int i = 0; i < SIDES; i++) {
        float a = i * 6.2831853f / SIDES, z = (i + 1) * 6.2831853f / SIDES;
        SpriteVertex v[4];
        corner(&v[0], x, y, r, g, b); corner(&v[1], x + cosf(a) * size, y + sinf(a) * size, 0, 0, 0); corner(&v[2], x + cosf(z) * size, y + sinf(z) * size, 0, 0, 0); v[3] = v[0];
        sprite_add(1, 0, 5, 2, v);
    }
}
static void words(const char* text, float y, unsigned char shade) {
    static const int liked[] = {6, 5, 4, 3, 2, 1, 0, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17};
    PfxFontSlot* font = 0;
    for (int i = 0; i < 18 && font == 0; i++) if (font_table[liked[i]].slot.face && font_table[liked[i]].slot.metrics) font = &font_table[liked[i]].slot;
    if (font == 0) return;
    static PfxFontString s;
    pfxfont_string_init(&s); pfxfont_string_set(&s, font, text, 0, 0);
    for (PfxFontInstance* i = &s.instance0; i; i = i->next) i->rgba[0] = i->rgba[1] = i->rgba[2] = shade;
    pfxfont_begin_render(); pfxfont_string_render(&s, (640 - s.width) / 2, screen_height - y); pfxfont_end_render();
    pfxfont_string_cleanup(&s);
}

/* Over everything flat. The first page's square goes beyond white, which no colour here can say: the renderer draws it. */
void hdr_setup_draw(void) {
    renderer_hdr_square(page == 1 ? hdr_room() : 0);
    if (page == 0 || !renderer_bright()) return;
    sprites_clear(1);
    native_menu_layer(1);
    box(-400, 0, 1040, 480, 0);
    words("HDR SETUP", 40, 255);
    if (page == 1) {
        words("GO RIGHT UNTIL THE SMALL SQUARE", 80, 170); words("HAS JUST DISAPPEARED", 102, 170);
    } else {
        words("HOW BRIGHT SHOULD FIRE, SPARKS", 80, 170); words("AND MAGIC SHINE?", 102, 170);
        for (int i = 0; i < 2; i++) {
            light(180, 235, 70 - 30 * i, 255, 120, 20); light(320, 235, 70 - 30 * i, 70, 150, 255); light(460, 235, 70 - 30 * i, 230, 230, 255);
        }
    }
    int at = page == 1 ? room() : glow(), most = page == 1 ? ROOMS : GLOWS;
    float each = 200.0f / most;
    for (int i = 0; i < most; i++) box(220 + i * each, 350, 220 + (i + 1) * each - 3, 362, i <= at ? 190 : 45);
    words("LEFT AND RIGHT: CHANGE", 395, 130); words(page == 1 ? "CONFIRM: NEXT     BACK: CANCEL" : "CONFIRM: DONE     BACK: CANCEL", 417, 130);
    native_menu_layer(0);
}
