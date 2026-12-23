/* Part 2 of attack.c: online.c against a player who holds the right keys and sends whatever they like. The game itself is left out. */
#include "../../src/online.c"
static int together, ticks, backs;
static uint8_t next[NET_PLAIN]; static int have;
int net_host(const char* n) { return 1; } int net_port(void) { return 1; } int net_join(const char* c) { return 1; } void net_look(void) {}
int net_invite(const char a[NET_WAYS][16], char c[NET_CODE]) { return 0; }
int net_found(int i, char n[NET_NAME]) { return 0; } int net_join_found(int i) { return 0; } void net_close(void) {} int net_state(void) { return NET_TOGETHER; }
void net_greeting(const uint8_t m[NET_HELLO]) {} uint64_t net_heard(void) { return 0; } uint64_t net_ns(void) { return SDL_GetTicksNS() * 50; } uint64_t net_ms(void) { return net_ns() / 1000000; }
int net_own_address(char o[16]) { return 0; } int net_tailscale_address(char o[16]) { return 0; }
int tailnet_state(void) { return 0; } int tailnet_address(char o[16]) { return 0; } void tailnet_end(void) {}
void door_open(int p) {} void door_close(void) {} void door_wait(void) {} int door_state(void) { return 0; } int door_address(char o[16]) { return 0; }
void agree(unsigned int a[3]) { a[0] = (unsigned)now * 3; a[1] = a[2] = 0; }
void online_tick(const unsigned int b[2]) { if (b[0] > 65535 || b[1] > 65535) { puts("no buttons"); exit(1); } ticks++; }
void sound_ticked(void) {} void sound_back(void) {} void sound_settled(void) {} void sound_by_ticks(int o) {} void renderer_went_back(void) {}
static int marks; void rewind_start(void) { marks = 0; } void rewind_mark(void) { marks++; }
int rewind_back(int n) { if (n < 1 || n > REWIND_MOST || n > marks) { printf("back %d of %d\n", n, marks); exit(1); } marks -= n; marks++; marks--; marks += 1; backs++; return 1; }
void save_shut(int o) {} void flow_rules(OnlineRules* r) { *r = (OnlineRules){2, 2, 60, 5, 3, 1, 0, 0}; }
void flow_keys(unsigned char k[ONLINE_KEYS]) { memset(k, 3, ONLINE_KEYS); } int flow_rules_good(const OnlineRules* r) { return r->rounds < 4; }
void flow_online(int m, const OnlineRules* r, unsigned int s, const unsigned char k[2][ONLINE_KEYS]) { for (int i = 0; i < 2 * ONLINE_KEYS; i++) if (k[i / ONLINE_KEYS][i % ONLINE_KEYS] > 16) exit(1); if (m < 0 || m >= ONLINE_MODES || r->rounds > 3) exit(1); together = 1; } void flow_online_over(void) { together = 0; }
int flow_online_left(void) { return 0; } static int guess_now = 1; int flow_moving(void) { return 0; } int flow_can_guess(void) { return guess_now; }

static uint32_t r32(void) { static const uint32_t odd[] = {0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0xFFFFFF00, 255, 256, 257}; int k = SDL_rand(4); return k == 0 ? odd[SDL_rand(9)] : k == 1 ? SDL_rand_bits() : (uint32_t)(now + SDL_rand(41) - 20); }
static int their_planned;
int net_receive(uint8_t p[NET_PLAIN]) { if (!have) return 0; have--; memcpy(p, next, NET_PLAIN);
    if (have) { uint8_t* q = next; if (SDL_rand(3)) { *q++ = SDL_rand(20) ? PLAY : (uint8_t)SDL_rand(6); *q++ = (uint8_t)(SDL_rand(5) ? SDL_rand(26) : SDL_rand(256)); for (int i = 0; i < 7; i++) put32(&q, r32()); } for (; q < next + NET_PLAIN; q++) *q = (uint8_t)SDL_rand(256); }
    return 1; }
/* a fair player, mostly: so that the match gets on between the attacks */
void net_send(const uint8_t plain[NET_PLAIN]) { }
int main(int argc, char** argv) {
    int seconds = argc > 1 ? atoi(argv[1]) : 20, matches = 0; Uint64 end = SDL_GetTicks() + (Uint64)seconds * 1000; long all = 0;
    SDL_srand(argc > 2 ? (Uint64)atoi(argv[2]) : 1);
    while (SDL_GetTicks() < end) {
        uint8_t a[NET_HELLO]; for (int i = 0; i < NET_HELLO; i++) a[i] = (uint8_t)SDL_rand(SDL_rand(3) ? 4 : 256);
        hosting = SDL_rand(2);
        if (!hosting) { said = 0; online_answered(a); if (said) continue; } else { uint8_t t[NET_HELLO]; flow_rules(&rules); mode = SDL_rand(ONLINE_MODES); online_answer(a, t); }
        begin(); matches++; their_planned = 0;
        for (int i = 0; i < 2000 && on; i++) {
            uint8_t* q = next; int n = SDL_rand(SDL_rand(2) ? 3 : 2), wild = SDL_rand(40) == 0;
            if (SDL_rand(100) == 0) guess_now = !guess_now;
            *q++ = PLAY; *q++ = (uint8_t)n; put32(&q, (uint32_t)now); put32(&q, (uint32_t)(SDL_min(planned - 1, SDL_max(has_mine, planned - 3)))); put32(&q, (uint32_t)(last + 1)); put32(&q, (uint32_t)-1); put32(&q, 0); put32(&q, (uint32_t)net_ms()); put32(&q, 0);
            for (; q < next + NET_PLAIN; q++) *q = (uint8_t)SDL_rand(256);
            have = 1 + (wild ? SDL_rand(5) : 0);
            if (SDL_rand(4) == 0) have = 0;
            online_step(SDL_rand_bits());
            if (on && (now < 0 || last >= now + RING || planned > now + RING)) { puts("lost count"); exit(1); }
        }
        all += ticks; ticks = 0; if (on) over("done");
    }
    printf("%d matches with a player who cheats, %ld ticks, went back %d times\n", matches, all, backs);
}
