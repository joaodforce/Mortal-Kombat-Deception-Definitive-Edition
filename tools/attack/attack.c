/* Throws broken, copied, reordered and made-up packets at the code that reads the network, with the compiler's memory checks on (run.sh).
   Part 1: strangers against net.c. None may get through, and a match under attack must go on. Part 2: a player with the right keys but a
   program of their own against online.c. The match may end, but nothing else may happen. */
#include <SDL3/SDL.h>
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/net.h"
#define SIDE(x) int x##net_host(const char*), x##net_invite(const char (*)[16], char*), x##net_join(const char*), x##net_state(void), x##net_receive(uint8_t*), x##net_found(int, char*), x##net_join_found(int); void x##net_send(const uint8_t*), x##net_close(void), x##net_look(void), x##net_greeting(const uint8_t*);
SIDE(host_) SIDE(guest_)
typedef struct Packet { int n; uint8_t p[300]; } Packet;
static Packet queue[2][512], seen[512];
static int count[2], seen_count, attack, answers;
static uint32_t r(uint32_t n) { return (uint32_t)SDL_rand((int)n); }
static void push(int to, const Packet* p) { if (count[to] < 512) queue[to][count[to]++] = *p; }
static void strangers(int to) {
    Packet p = {0};
    int kind = (int)r(6);
    if (kind < 4 && seen_count) {
        p = seen[r((uint32_t)SDL_min(seen_count, 512))];
        if (kind == 1) for (int i = (int)r(4) + 1; i--;) p.p[r((uint32_t)p.n)] ^= (uint8_t)(1 << r(8));
        if (kind == 2) p.n = (int)r(300);
        if (kind == 3) p.p[3] = (uint8_t)r(8);
    } else {
        static const int sizes[] = {64, 140, 124, 0, 1, 3, 4, 299};
        p.n = r(3) ? sizes[r(8)] : (int)r(300);
        for (int i = 0; i < p.n; i++) p.p[i] = (uint8_t)r(256);
        if (r(4) && p.n > 3) { memcpy(p.p, "MKD", 3); p.p[3] = (uint8_t)(1 + r(6)); }
    }
    push(to, &p);
}
ssize_t test_send(int host, const void* what, size_t n) {
    Packet p = {(int)n}; memcpy(p.p, what, n);
    seen[seen_count++ % 512] = p; push(!host, &p);
    if (attack) for (int i = 0; i < attack; i++) strangers((int)r(2));
    return (ssize_t)n;
}
ssize_t test_receive(int host, void* to, size_t n, struct sockaddr* from) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)(26004 + !host)), .sin_addr.s_addr = htonl(0x7F000001)};
    if (count[host] == 0) { errno = EAGAIN; return -1; }
    int i = attack ? (int)r((uint32_t)SDL_min(count[host], 4)) : 0;
    Packet p = queue[host][i];
    memmove(&queue[host][i], &queue[host][i + 1], sizeof p * (size_t)(--count[host] - i));
    memcpy(from, &a, sizeof a);
    size_t size = SDL_min((size_t)p.n, n); memcpy(to, p.p, size);
    return (ssize_t)size;
}
void host_online_answer(const uint8_t* t, uint8_t* a) { for (int i = 0; i < NET_HELLO; i++) if (t[i] != (uint8_t)(i * 3)) { puts("a hello that nobody said"); exit(1); } memset(a, 77, NET_HELLO); }
void guest_online_answered(const uint8_t* a) { for (int i = 0; i < NET_HELLO; i++) if (a[i] != 77) { puts("an answer that nobody gave"); exit(1); } answers++; }
void host_online_answered(const uint8_t* a) { puts("the host was answered"); exit(1); }
void guest_online_answer(const uint8_t* t, uint8_t* a) { puts("the guest was asked"); exit(1); }

static void match(int hard) {
    char code[NET_CODE], ways[3][16] = {"127.0.0.1"}; uint8_t hello[NET_HELLO], p[NET_PLAIN]; char name[NET_NAME];
    unsigned got[2] = {0, 0}, sent = 0; static uint8_t had[2][20000]; memset(had, 0, sizeof had);
    for (int i = 0; i < NET_HELLO; i++) hello[i] = (uint8_t)(i * 3);
    count[0] = count[1] = 0; attack = 0;
    if (!host_net_host("A \x01\xff%s NAME THAT IS TOO LONG") || !host_net_invite(ways, code)) { puts("no host"); exit(1); }
    guest_net_look(); while (host_net_receive(p)) {} while (guest_net_receive(p)) {}
    for (int i = 0; guest_net_found(i, name); i++) for (const char* c = name; *c; c++) if (!(SDL_isalnum(*c) || *c == ' ' || *c == '-' || *c == '.')) { puts("a name with odd letters"); exit(1); }
    for (int i = 0; i < 300; i++) { char bad[NET_CODE + 40]; int n = (int)r(NET_CODE + 39); for (int k = 0; k < n; k++) bad[k] = r(4) && k < NET_CODE ? code[k] : (char)(1 + r(255)); bad[n] = 0; if (strcmp(bad, code) && !strstr(bad, code) && guest_net_join(bad)) { puts("a wrong invite was taken"); exit(1); } }
    guest_net_greeting(hello); if (!guest_net_join(code)) { puts("the invite does not work"); exit(1); }
    attack = hard;
    for (int turn = 0; turn < 3000; turn++) {
        uint8_t out[NET_PLAIN] = {0};
        if (turn % 50 == 0 && guest_net_state() == NET_JOINING) SDL_Delay(1);
        ++sent; memcpy(out, &sent, 4); for (int i = 4; i < NET_PLAIN; i++) out[i] = (uint8_t)(sent * 7 + (unsigned)i);
        if (host_net_state() == NET_TOGETHER) host_net_send(out);
        if (guest_net_state() == NET_TOGETHER) guest_net_send(out);
        for (int side = 0; side < 2; side++) while (side ? host_net_receive(p) : guest_net_receive(p)) {
            unsigned n; memcpy(&n, p, 4);
            for (int i = 4; i < NET_PLAIN; i++) if (p[i] != (uint8_t)(n * 7 + (unsigned)i)) { puts("a packet nobody sent"); exit(1); }
            if (n >= 20000 || had[side][n]++) { puts("a packet came twice"); exit(1); }
            got[side]++;
        }
        if (host_net_state() == NET_HOSTING && guest_net_state() == NET_JOINING && turn > 200) SDL_Delay(1);
    }
    if (got[0] < 1000 || got[1] < 1000) { printf("the match did not go on: %u %u\n", got[0], got[1]); exit(1); }
    host_net_close(); guest_net_close();
}
int main(int argc, char** argv) {
    int seconds = argc > 1 ? atoi(argv[1]) : 20, n = 0; Uint64 end = SDL_GetTicks() + (Uint64)seconds * 1000;
    SDL_srand(argc > 2 ? (Uint64)atoi(argv[2]) : 1);
    match(0);
    while (SDL_GetTicks() < end) { match(1 + (int)r(6)); n++; }
    printf("%d matches under attack, %d packets\n", n, seen_count);
}
