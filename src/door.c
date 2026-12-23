/* See door.h. First UPnP (third_party/miniupnpc), then NAT-PMP (RFC 6886). A port stays open for an hour at most unless it is asked for
   again, so a crash leaves nothing open for long. If the router does neither, a public STUN server (RFC 5389) is asked how this home looks
   from outside: the player may have opened the port by hand.
   MKD_ROUTER is for tests: "none" leaves the router alone, anything else is the address of a made-up router's description. */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <TargetConditionals.h>
#if !TARGET_OS_TV
#include <net/route.h>
#include <sys/sysctl.h>
#endif
#endif
#include "host_data.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "door.h"
#include "miniupnpc.h"
#include "upnpcommands.h"
#ifdef _WIN32
typedef SOCKET Socket;
#define NO_SOCKET INVALID_SOCKET
#define close closesocket
#else
typedef int Socket;
#define NO_SOCKET (-1)
#endif

enum { LEASE = 3600, UPNP = 1, PMP };
typedef struct Router { int kind, for_good; char url[256], service[128], here[64], outside[64], gateway[16]; } Router;
static SDL_Thread* thread;
static SDL_AtomicInt state, wanted, ending;     /* wanted: the port, or 0 */
static SDL_Mutex* lock;         /* for the address */
static char address[16];
static int port;                /* the thread's: what it works on */

static int is_public(const char* ip) {
    unsigned a, b, c, d;
    if (sscanf(ip, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return 0;
    return !(a == 0 || a == 10 || a == 127 || a >= 224 || (a == 100 && (b & 0xC0) == 64) || (a == 169 && b == 254) || (a == 172 && (b & 0xF0) == 16) || (a == 192 && b == 168)
        || (a == 192 && b == 0 && (c == 0 || c == 2)) || (a == 198 && (b == 18 || b == 19)) || (a == 198 && b == 51 && c == 100) || (a == 203 && b == 0 && c == 113));
}
static void set_address(const char* ip) { SDL_LockMutex(lock); SDL_strlcpy(address, ip, sizeof address); SDL_UnlockMutex(lock); }

/* ---- UPnP ---- */
static int upnp_find(Router* r) {
    struct UPNPUrls urls; struct IGDdatas data;
    const char* made_up = getenv("MKD_ROUTER");
    int err = 0, kind;
    memset(&urls, 0, sizeof urls); memset(&data, 0, sizeof data);
    if (made_up) { kind = UPNP_GetIGDFromUrl(made_up, &urls, &data, r->here, sizeof r->here) ? UPNP_CONNECTED_IGD : 0; }
    else {
        struct UPNPDev* all = upnpDiscover(2000, 0, 0, 0, 0, 2, &err);
        if (all == 0) return 0;
        kind = UPNP_GetValidIGD(all, &urls, &data, r->here, sizeof r->here, r->outside, sizeof r->outside);
        freeUPNPDevlist(all);
    }
    if ((kind == UPNP_CONNECTED_IGD || kind == UPNP_PRIVATEIP_IGD) && urls.controlURL) {
        r->kind = UPNP;
        SDL_strlcpy(r->url, urls.controlURL, sizeof r->url); SDL_strlcpy(r->service, data.first.servicetype, sizeof r->service);
        if (r->outside[0] == 0 && UPNP_GetExternalIPAddress(r->url, r->service, r->outside)) r->outside[0] = 0;
    }
    if (kind) FreeUPNPUrls(&urls);
    return r->kind == UPNP;
}
static int upnp_ask(Router* r) {
    char p[8], client[64] = "", inside[8] = "", on[8] = "", what[80] = "", lease[16] = "";
    SDL_snprintf(p, sizeof p, "%d", port);
    int e = UPNP_AddPortMapping(r->url, r->service, p, p, r->here, "MK Deception", "UDP", 0, r->for_good ? "0" : "3600");
    if (e == 725 && !r->for_good) { r->for_good = 1; e = UPNP_AddPortMapping(r->url, r->service, p, p, r->here, "MK Deception", "UDP", 0, "0"); }      /* some routers only do it until told otherwise */
    if (e == UPNPCOMMAND_SUCCESS) return 1;
    return UPNP_GetSpecificPortMappingEntry(r->url, r->service, p, "UDP", 0, client, inside, what, on, lease) == UPNPCOMMAND_SUCCESS && !strcmp(client, r->here) && atoi(inside) == port;
}

/* ---- NAT-PMP ---- */
static int gateway(char to[16]) {
#ifdef _WIN32
    MIB_IPFORWARDROW row; struct in_addr a;
    if (GetBestRoute(inet_addr("192.0.2.1"), 0, &row) != NO_ERROR || !row.dwForwardNextHop) return 0;
    a.s_addr = row.dwForwardNextHop;
    return inet_ntop(AF_INET, &a, to, 16) != 0;
#elif defined(__APPLE__) && !TARGET_OS_TV
    int mib[6] = {CTL_NET, PF_ROUTE, 0, AF_INET, NET_RT_FLAGS, RTF_GATEWAY}, found = 0;
    size_t len = 0; char* all;
    if (sysctl(mib, 6, 0, &len, 0, 0) || len == 0 || (all = malloc(len)) == 0) return 0;
    if (sysctl(mib, 6, all, &len, 0, 0)) { free(all); return 0; }
    for (char* p = all; p + sizeof(struct rt_msghdr) <= all + len && !found;) {
        struct rt_msghdr* m = (struct rt_msghdr*)p;
        struct sockaddr *s = (struct sockaddr*)(m + 1), *dst = 0, *gw = 0;
        if (m->rtm_msglen == 0) break;
        for (int i = 0; i < RTAX_MAX && (char*)s < p + m->rtm_msglen; i++) if (m->rtm_addrs & 1 << i) {
            if (i == RTAX_DST) dst = s;
            if (i == RTAX_GATEWAY) gw = s;
            s = (struct sockaddr*)((char*)s + (s->sa_len ? (s->sa_len + 3) & ~3 : 4));
        }
        if (dst && gw && dst->sa_family == AF_INET && gw->sa_family == AF_INET && ((struct sockaddr_in*)dst)->sin_addr.s_addr == 0) found = inet_ntop(AF_INET, &((struct sockaddr_in*)gw)->sin_addr, to, 16) != 0;
        p += m->rtm_msglen;
    }
    free(all);
    return found;
#else
    return 0;
#endif
}
static void patience(Socket s, int ms) {
#ifdef _WIN32
    DWORD t = ms;
#else
    struct timeval t = {ms / 1000, ms % 1000 * 1000};
#endif
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&t, sizeof t);
}
static int pmp(const char* to, const uint8_t* ask, int size, uint8_t answer[16]) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(5351)};
    int n = -1;
    Socket s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == NO_SOCKET) return -1;
    if (inet_pton(AF_INET, to, &a.sin_addr) == 1 && connect(s, (struct sockaddr*)&a, sizeof a) == 0)
        for (int wait = 250; wait <= 1000 && n < 0; wait *= 2) {
            patience(s, wait);
            if (send(s, (const char*)ask, size, 0) != size) break;
            n = (int)recv(s, (char*)answer, 16, 0);
            if (n >= 4 && (answer[0] || answer[1] != ask[1] + 128 || answer[2] || answer[3])) n = -1;
        }
    close(s);
    return n;
}
static int pmp_find(Router* r) {
    uint8_t ask[2] = {0, 0}, a[16];
    if (!gateway(r->gateway) || pmp(r->gateway, ask, 2, a) < 12) return 0;
    SDL_snprintf(r->outside, sizeof r->outside, "%d.%d.%d.%d", a[8], a[9], a[10], a[11]);
    r->kind = PMP;
    return 1;
}
static int pmp_ask(Router* r, int seconds) {
    uint8_t ask[12] = {0, 1, 0, 0, (uint8_t)(port >> 8), (uint8_t)port, seconds ? (uint8_t)(port >> 8) : 0, seconds ? (uint8_t)port : 0, 0, 0, (uint8_t)(seconds >> 8), (uint8_t)seconds}, a[16];
    return pmp(r->gateway, ask, 12, a) == 16 && (seconds == 0 || (a[10] << 8 | a[11]) == port);
}

/* ---- STUN ---- */
static int stun(const char* host, const char* service, char to[16]) {
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_DGRAM}, *all = 0;
    uint8_t ask[20] = {0, 1, 0, 0, 0x21, 0x12, 0xA4, 0x42}, a[512];
    int found = 0;
    if (getaddrinfo(host, service, &hints, &all)) return 0;
    for (int i = 8; i < 20; i++) ask[i] = (uint8_t)SDL_rand_bits();
    Socket s = socket(AF_INET, SOCK_DGRAM, 0);
    if (all && s != NO_SOCKET && connect(s, all->ai_addr, (int)all->ai_addrlen) == 0) for (int again = 0; again < 2 && !found; again++) {
        patience(s, 700);
        if (send(s, (const char*)ask, sizeof ask, 0) != sizeof ask) break;
        int n = (int)recv(s, (char*)a, sizeof a, 0);
        if (n < 20 || a[0] != 1 || a[1] != 1 || memcmp(a + 4, ask + 4, 16)) continue;
        for (int at = 20; at + 12 <= n && !found; at += 4 + ((a[at + 2] << 8 | a[at + 3]) + 3 & ~3))
            if (a[at] == 0 && a[at + 1] == 0x20 && a[at + 3] == 8 && a[at + 5] == 1) { SDL_snprintf(to, 16, "%d.%d.%d.%d", a[at + 8] ^ 0x21, a[at + 9] ^ 0x12, a[at + 10] ^ 0xA4, a[at + 11] ^ 0x42); found = 1; }
    }
    if (s != NO_SOCKET) close(s);
    freeaddrinfo(all);
    return found;
}

/* ---- the thread: it stays, and brings the router to what is wanted last ---- */
static int ask(Router* r) { return r->kind == UPNP ? upnp_ask(r) : pmp_ask(r, LEASE); }
static void tell(int p, int now) { if (SDL_GetAtomicInt(&wanted) == p) SDL_SetAtomicInt(&state, now); }
static int find(Router* r) {
    const char* test = getenv("MKD_ROUTER");
    char seen[16];
    memset(r, 0, sizeof *r);
    if (test && !strcmp(test, "none")) { tell(port, DOOR_NO); return 0; }
    if (upnp_find(r) || (!test && pmp_find(r))) {
        if (!is_public(r->outside)) { tell(port, DOOR_SHARED); return 0; }
        if (SDL_GetAtomicInt(&wanted) != port) return 0;
        if (ask(r)) { set_address(r->outside); tell(port, DOOR_OPEN); return 1; }
    }
    if (!test && SDL_GetAtomicInt(&wanted) == port && (stun("stun.l.google.com", "19302", seen) || stun("stun.cloudflare.com", "3478", seen))) set_address(seen);
    tell(port, DOOR_NO);
    return 0;
}
static int SDLCALL work(void* unused) {
    Router r;
    int open = 0;
    Uint64 asked = 0;
    for (;; SDL_Delay(50)) {
        int want = SDL_GetAtomicInt(&wanted), last = SDL_GetAtomicInt(&ending);
        if (open && (want != port || last)) {
            char p[8]; SDL_snprintf(p, sizeof p, "%d", port);
            if (r.kind == UPNP) UPNP_DeletePortMapping(r.url, r.service, p, "UDP", 0); else pmp_ask(&r, 0);
            open = 0;
        }
        if (last) return 0;
        if (want != port) { port = want; if (port) { set_address(""); open = find(&r); asked = SDL_GetTicks(); } }
        if (open && !r.for_good && SDL_GetTicks() - asked > LEASE * 500) { ask(&r); asked = SDL_GetTicks(); }
    }
}
void door_wait(void) { if (thread) { SDL_SetAtomicInt(&ending, 1); SDL_WaitThread(thread, 0); thread = 0; } }
void door_close(void) { SDL_SetAtomicInt(&wanted, 0); SDL_SetAtomicInt(&state, DOOR_SHUT); }
void door_open(int p) {
#ifdef _WIN32
    static int started; WSADATA w; if (!started && !(started = WSAStartup(MAKEWORD(2, 2), &w) == 0)) return;
#endif
    if (lock == 0) lock = SDL_CreateMutex();
    if (SDL_GetAtomicInt(&wanted) == p) return;
    SDL_SetAtomicInt(&state, DOOR_ASKING); SDL_SetAtomicInt(&wanted, p);
    if (thread == 0 && (thread = SDL_CreateThread(work, "router", 0)) == 0) SDL_SetAtomicInt(&state, DOOR_NO);
}
int door_state(void) { return SDL_GetAtomicInt(&state); }
int door_address(char out[16]) {
    if (lock == 0) return 0;
    SDL_LockMutex(lock); memcpy(out, address, 16); SDL_UnlockMutex(lock);
    return out[0] != 0;
}
