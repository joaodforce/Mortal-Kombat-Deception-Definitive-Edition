/* Online play. Both computers run the whole game and send each other nothing but buttons. A tick needs both players' buttons, and the
   other's are late by as long as the line is. In a fight the game does not wait for them: it goes on as if the other still held what
   they held last. When that turns out wrong, it goes back to where it went wrong and plays those ticks again, all before the next
   picture. What a player presses here takes effect a little later on both sides (DELAY), which hides most of that.
   In menus, where a tick can load a whole arena, it waits instead, and the delay grows with the line.
   Now and then the two compare what they came to. If that differs, the match ends: it could only get stranger. */
#include "host_data.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "agree.h"
#include "door.h"
#include "msl.h"
#include "net.h"
#include "tailnet.h"
#include "online.h"
#include "rewind.h"
#include "scene.h"

enum { VERSION = 18 /* higher whenever a tick can come out differently */, DELAY = 2, FURTHEST = 7, RING = 256, SENT_MOST = 24, SILENCE = 10000, CHECK_EVERY = 8 };
enum { PLAY = 1, LEFT, DRIFTED };
enum { FINE, OTHER_VERSION, OTHER_FILES };

static int hosting, on, mode, searching, me;
_Static_assert(ONLINE_FOUND == NET_FOUND, "the same list");
_Static_assert(2 + sizeof(OnlineRules) + 4 + NET_NAME + ONLINE_KEYS <= NET_HELLO, "room for the answer");
static OnlineRules rules;
static uint8_t keys[2][ONLINE_KEYS];     /* each player's own button configuration, which works for them online too */
static unsigned int seed;
static char name[NET_NAME];
static const char* said;

static unsigned short mine[RING], theirs[RING], used[RING];     /* used: what the other's buttons were taken to be */
static unsigned int sums[RING];
static int now, last, planned, has_mine, wrong, marking, held_back;       /* last: the other's buttons are known up to this tick; planned: ours are up to before this one */
static int check_at, their_now; static unsigned int check; static int check_waits;
static unsigned int waiting_buttons;
static int waiting_place = -1;
static uint64_t their_clock, their_clock_at, sent_at, now_at;
static float trip, lead;                /* ms there and back; ticks we are ahead */
static struct { int backs, ticks, furthest, waits, eased, checks; } count;

/* ---- numbers in a packet ---- */
static void put32(uint8_t** p, uint32_t v) { for (int i = 0; i < 4; i++) *(*p)++ = (uint8_t)(v >> 8 * i); }
static uint32_t get32(const uint8_t** p) { uint32_t v = 0; for (int i = 0; i < 4; i++) v |= (uint32_t)*(*p)++ << 8 * i; return v; }

/* ---- before a match ---- */
/* The names and sizes of the files that a fight is made of: both need the same ones. */
static SDL_EnumerationResult SDLCALL add_file(void* to, const char* folder, const char* file) {
    size_t n = strlen(file); SDL_PathInfo info; char path[1536]; uint32_t h = 2166136261u;
    if (n < 4 || (strcmp(file + n - 4, ".ssf") && strcmp(file + n - 4, ".SSF"))) return SDL_ENUM_CONTINUE;
    SDL_snprintf(path, sizeof path, "%s/%s", folder, file);
    if (!SDL_GetPathInfo(path, &info)) return SDL_ENUM_CONTINUE;
    for (const char* c = file; *c; c++) h = (h ^ (uint8_t)SDL_tolower(*c)) * 16777619u;
    *(uint32_t*)to += (h ^ (uint32_t)info.size) * 16777619u;        /* in any order */
    return SDL_ENUM_CONTINUE;
}
static uint32_t files(void) {
    static uint32_t sum;
    if (sum) return sum;
    /* the whole path: on an iPhone and an Apple TV, SDL looks for a short one among the app's documents and not where the program is */
    char* here = SDL_GetCurrentDirectory(); char folder[1024];
    SDL_snprintf(folder, sizeof folder, "%sdata", here ? here : ""); SDL_free(here);
    if (!SDL_EnumerateDirectory(folder, add_file, &sum) || sum == 0) fprintf(stderr, "online: cannot list the game's files: %s\n", SDL_GetError());
    return sum;
}

static void begin(void) {
    memset(mine, 0, sizeof mine); memset(theirs, 0, sizeof theirs); memset(&count, 0, sizeof count);
    now = 0; planned = DELAY; last = DELAY - 1; has_mine = -1; wrong = -1; marking = held_back = 0; check_at = -1; check_waits = 0; waiting_buttons = 0; waiting_place = -1;
    trip = lead = 0; their_now = 0; their_clock = 0;
    me = hosting ? 0 : 1; on = 1; searching = 0; said = 0;
    save_shut(1);
    flow_online(mode, &rules, seed, keys);
    sound_by_ticks(1);
}
static void over(const char* why) {
    if (getenv("MKD_AGREE")) printf("online: over in tick %d, %s\n", now, why);
    int was = on;
    on = searching = 0; said = why;
    net_close(); door_close();
    if (was) { sound_by_ticks(0); flow_online_over(); save_shut(0); }
}

static void take_keys(uint8_t to[ONLINE_KEYS], const uint8_t* from) { for (int i = 0; i < ONLINE_KEYS; i++) to[i] = from[i] <= 16 ? from[i] : 0; }
static void put_greeting(void) {
    uint8_t g[NET_HELLO] = {0}, *p = g;
    put32(&p, VERSION); put32(&p, files()); memcpy(p, name, NET_NAME - 1);
    flow_keys(keys[1]); memcpy(p + NET_NAME, keys[1], ONLINE_KEYS);
    net_greeting(g);
}
void online_answer(const uint8_t t[NET_HELLO], uint8_t a[NET_HELLO]) {
    const uint8_t* p = t; uint32_t version = get32(&p), sum = get32(&p);
    a[0] = version != VERSION ? OTHER_VERSION : sum != files() ? OTHER_FILES : FINE; a[1] = (uint8_t)mode;
    memcpy(a + 2, &rules, sizeof rules);
    uint8_t* q = a + 2 + sizeof rules; put32(&q, seed); memcpy(q, name, NET_NAME - 1); memcpy(q + NET_NAME, keys[0], ONLINE_KEYS);
    take_keys(keys[1], p + NET_NAME);
}
void online_answered(const uint8_t a[NET_HELLO]) {
    if (a[0] == OTHER_VERSION) { over("The other player has another version of the game"); return; }
    if (a[0] == OTHER_FILES) { over("The other player's game was made from other discs"); return; }
    if (a[0] != FINE || a[1] >= ONLINE_MODES) { over("The other player's game answered nonsense"); return; }
    mode = a[1]; memcpy(&rules, a + 2, sizeof rules);
    if (!flow_rules_good(&rules)) { over("The other player's game answered nonsense"); return; }
    const uint8_t* p = a + 2 + sizeof rules; seed = get32(&p); take_keys(keys[0], p + NET_NAME);
}

static void take_name(const char* n) { SDL_strlcpy(name, n ? n : "", sizeof name); }
static uint64_t hosted_at;
int online_host(int m, const char* n) {
    online_leave(); said = 0;
    take_name(n); mode = m; hosting = 1; flow_rules(&rules); flow_keys(keys[0]); seed = SDL_rand_bits();
    if (net_host(name)) { hosted_at = SDL_GetTicks(); door_open(net_port()); return 1; }
    said = "Another program is using the network ports";
    return 0;
}
int online_join(const char* invite, const char* n) {
    online_leave(); said = 0;
    take_name(n); hosting = 0; put_greeting();
    if (invite == 0) { searching = 1; return 1; }
    if (net_join(invite)) return 1;
    said = "That is not an invite, or part of it is missing";
    return 0;
}
void online_look(void) {
    static uint64_t asked; uint8_t packet[NET_PLAIN];
    if (online_busy()) return;
    if (net_ms() - asked > 500) { asked = net_ms(); net_look(); }
    while (net_receive(packet)) {}
}
int online_found(int i, char who[16]) { return net_found(i, who); }
int online_join_found(int i, const char* n) {
    said = 0; take_name(n); hosting = 0; put_greeting();
    if (net_join_found(i)) return 1;
    said = "That player is no longer there";
    return 0;
}
/* For tests, MKD_CLIPBOARD=file stands for the clipboard, so that the player's own is left alone. */
static char* copied_text(void) { const char* f = getenv("MKD_CLIPBOARD"); return f ? (char*)SDL_LoadFile(f, 0) : SDL_GetClipboardText(); }
static int copy_text(const char* t) { const char* f = getenv("MKD_CLIPBOARD"); return f ? SDL_SaveFile(f, t, SDL_strlen(t)) : SDL_SetClipboardText(t); }
int online_join_copied(const char* n) {
    char* text = copied_text();
    int ok = online_join(text ? text : "", n);
    SDL_free(text);
    if (!ok) said = "Copy the invite you were sent first, then choose this line";
    return ok;
}
int online_invite(char code[NET_CODE]) {
    char ways[NET_WAYS][16] = {{0}};
    if (!door_address(ways[0])) ways[0][0] = 0;
    if (!tailnet_address(ways[1]) && !net_tailscale_address(ways[1])) ways[1][0] = 0;
    if (!net_own_address(ways[2])) ways[2][0] = 0;
    return net_invite((const char(*)[16])ways, code);
}
int online_copy_invite(void) { char code[NET_CODE]; return online_invite(code) && copy_text(code); }
int online_reach(void) {
    int d = door_state(), t = tailnet_state();
    if (t == TAILNET_STARTING && d != DOOR_OPEN && SDL_GetTicks() - hosted_at < 8000) return REACH_ASKING;
    if (t == TAILNET_ON && (d == DOOR_NO || d == DOOR_SHARED)) return REACH_TAILNET;
    return d == DOOR_ASKING ? REACH_ASKING : d == DOOR_OPEN ? REACH_ALL : d == DOOR_SHARED ? REACH_NEAR : REACH_BY_HAND;
}
void online_end(void) { online_leave(); door_wait(); tailnet_end(); }
int online_waits_for_answer(void) { return !hosting; }
void online_quiet(void) { said = 0; }
int online_on(void) { return on; }
int online_busy(void) { return on || searching || net_state() != NET_OFF; }
const char* online_said(void) { return said; }

/* ---- packets ---- */
static int known_to(void) { return SDL_min(last, now - 1); }        /* both players' buttons are known up to this tick, and it was played with them */
static void tell(int what) {
    uint8_t packet[NET_PLAIN] = {0}, *p = packet;
    int from = has_mine + 1, n = SDL_clamp(planned - from, 0, SENT_MOST), c = known_to() / CHECK_EVERY * CHECK_EVERY;
    if (now - c >= RING / 2 || known_to() < 0 || wrong >= 0) c = -1;
    *p++ = (uint8_t)what; *p++ = (uint8_t)n;
    put32(&p, now); put32(&p, last); put32(&p, from); put32(&p, c); put32(&p, c >= 0 ? sums[c % RING] : 0);
    put32(&p, (uint32_t)net_ms()); put32(&p, their_clock_at ? (uint32_t)(their_clock + (net_ms() - their_clock_at)) : 0);
    for (int i = 0; i < n; i++) { unsigned short b = mine[(from + i) % RING]; *p++ = (uint8_t)b; *p++ = (uint8_t)(b >> 8); }
    net_send(packet); sent_at = net_ms();
}
/* Whatever the other program sends, this can only come to other buttons, a wait, or the end of the match. */
static void hear(const uint8_t packet[NET_PLAIN]) {
    const uint8_t* p = packet;
    int what = *p++, n = *p++, at = (int)get32(&p), has = (int)get32(&p), from = (int)get32(&p), c = (int)get32(&p);
    unsigned int sum = get32(&p); uint32_t clock = get32(&p), echo = get32(&p);
    if (what == LEFT) { over("The other player left"); return; }
    if (what == DRIFTED) { over("The two games no longer matched"); return; }
    if (what != PLAY || n > SENT_MOST || at < 0 || at > now + RING / 4 || from < 0 || from > last + 1 || has < has_mine || has >= planned) return;
    has_mine = has;
    their_clock = clock; their_clock_at = net_ms();
    if (echo) { float t = (float)(int32_t)((uint32_t)net_ms() - echo); if (t >= 0 && t < 5000) trip = trip ? trip * 0.95f + t * 0.05f : t; }
    if (at >= their_now) { their_now = at; now_at = net_ms(); }
    for (int i = 0; i < n; i++, p += 2) {
        int t = from + i;
        if (t != last + 1 || t >= now + RING / 2) continue;
        theirs[t % RING] = (unsigned short)(p[0] | p[1] << 8); last = t;
        if (t < now && wrong < 0 && theirs[t % RING] != used[t % RING]) wrong = t;
    }
    if (c >= 0 && c > check_at) { check_at = c; check = sum; check_waits = 1; }
}
static int compare(void) {
    if (!check_waits || check_at > known_to() || wrong >= 0) return 1;
    check_waits = 0; count.checks++;
    return now - check_at >= RING / 2 || sums[check_at % RING] == check;
}

/* ---- ticks ---- */
static void one_tick(void) {
    int t = now % RING;
    unsigned int b[2], a[3];
    used[t] = now <= last ? theirs[t] : last >= 0 ? theirs[last % RING] : 0;
    b[me] = mine[t]; b[!me] = used[t];
    online_tick(b);
    sound_ticked(); agree(a); sums[t] = a[0] ^ a[1] * 31;
    now++;
}
static int replaying;
int online_replays(void) { return replaying; }
static void go_back(void) {
    int from = wrong, to = now;
    if (from < 0) return;
    wrong = -1;
    if (!marking || !rewind_back(to - from)) { over("The two games no longer matched"); return; }
    sound_back(); renderer_went_back();
    replaying = 1;
    for (now = from; now < to;) { if (now > from) rewind_mark(); one_tick(); }
    replaying = 0;
    sound_settled();
    count.backs++; count.ticks += to - from; count.furthest = SDL_max(count.furthest, to - from);
}

void online_wait(void) {
    uint8_t packet[NET_PLAIN];
    static uint64_t asked;
    if (searching && net_state() == NET_OFF) {
        if (net_ms() - asked > 500) { asked = net_ms(); net_look(); }
        while (net_receive(packet)) {}
        for (int i = 0; i < NET_FOUND && searching; i++) if (net_join_found(i)) searching = 0;
        return;
    }
    int heard = 0;
    while (net_receive(packet)) heard = 1;
    if (net_state() == NET_JOINING && net_heard() > SILENCE) { over("Nobody answered at that address"); return; }
    if (net_state() == NET_TOGETHER) { (void)heard; begin(); }
}

int online_step(unsigned int buttons) {
    uint8_t packet[NET_PLAIN];
    static int eased;
    if ((buttons & ONLINE_PLACE) == ONLINE_PLACE) buttons &= ~ONLINE_PLACE;       /* no thumb does that */
    waiting_buttons |= buttons;
    while (on && net_receive(packet)) hear(packet);
    if (!on) return 0;
    if (net_heard() > SILENCE) { over("The connection was lost"); return 0; }
    go_back();
    if (!on) return 0;
    if (!compare()) { for (int i = 0; i < 5; i++) tell(DRIFTED); over("The two games no longer matched"); return 0; }
    if (known_to() == now - 1 && flow_online_left()) { for (int i = 0; i < 5; i++) tell(LEFT); over("The match was left"); return 0; }

    int guess = flow_can_guess() && !flow_moving(), line = (int)SDL_ceilf(trip / 2 / (1000 / 60.0f)), delay = guess ? DELAY : SDL_clamp(line + 1, DELAY, 14);
    /* the one who is ahead has to guess more: let the other catch up, a tick now and then */
    float ahead = now - (their_now + (net_ms() - now_at + trip / 2) * 0.06f);
    lead = lead * 0.95f + SDL_clamp(ahead, -20, 20) * 0.05f;
    int wait = guess ? now - last > FURTHEST : now > last;
    if (!wait && guess && lead > 0.75f && ++eased > 12) { eased = 0; count.eased++; lead -= 0.5f; wait = 1; }
    if (planned <= now) delay = SDL_max(delay, 0);
    while (planned <= now + delay && planned - has_mine < RING / 2) {
        mine[planned++ % RING] = (unsigned short)(waiting_place >= 0 ? ONLINE_PLACE | waiting_place : waiting_buttons); held_back = 1;
        waiting_place = -1;
    }
    if (held_back) waiting_buttons = held_back = 0;
    if (!wait || net_ms() - sent_at > 15) tell(PLAY);
    if (wait) { count.waits++; return 0; }
    if (guess && !marking) { rewind_start(); marking = 1; }
    if (!guess) marking = 0;
    if (marking) rewind_mark();
    one_tick();
    return 1;
}

void online_point(int place) { waiting_place = place & 0xFFF; }
int online_me(void) { return me; }
void online_leave(void) {
    if (on) for (int i = 0; i < 5; i++) tell(LEFT);
    if (online_busy()) over("The match was left");
}
void online_report(void) {
    printf("online: %d ticks, %d ms there and back; went back %d times, %.1f ticks on average, %d at most; waited %d times, eased off %d times; ahead by %.1f; compared %d times\n", now, (int)trip, count.backs, count.backs ? (float)count.ticks / count.backs : 0,
           count.furthest, count.waits, count.eased, lead, count.checks);
}
