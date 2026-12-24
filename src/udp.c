/* See udp.h. */
#ifndef _WIN32
#define __APPLE_USE_RFC_3542
#endif
#include "udp.h"
#ifdef _WIN32
#include <mswsock.h>
#endif
#include <string.h>
#ifndef _WIN32
#include <ifaddrs.h>
#include <net/if.h>
#endif

static int ours(uint32_t a) { uint32_t h = ntohl(a); return a != 0 && h != 0xFFFFFFFF && h >> 28 != 14; }

#ifdef _WIN32
static LPFN_WSARECVMSG receive;
void udp_prepare(Socket s) {
    GUID id = WSAID_WSARECVMSG; DWORD n, yes = 1;
    receive = 0;
    if (setsockopt(s, IPPROTO_IP, IP_PKTINFO, (const char*)&yes, sizeof yes) == 0 && WSAIoctl(s, SIO_GET_EXTENSION_FUNCTION_POINTER, &id, sizeof id, &receive, sizeof receive, &n, 0, 0)) receive = 0;
}
int udp_send(Socket s, uint32_t from, const struct sockaddr_in* to, const void* p, int n) {
    if (ours(from)) {
        union { char room[WSA_CMSG_SPACE(sizeof(struct in_pktinfo))]; WSACMSGHDR align; } c = {0};
        WSABUF b = {(ULONG)n, (char*)p}; DWORD sent;
        WSAMSG m = {(struct sockaddr*)to, sizeof *to, &b, 1, {sizeof c.room, c.room}, 0};
        WSACMSGHDR* h = WSA_CMSG_FIRSTHDR(&m);
        struct in_pktinfo i = {0};
        i.ipi_addr.s_addr = from;
        h->cmsg_level = IPPROTO_IP; h->cmsg_type = IP_PKTINFO; h->cmsg_len = WSA_CMSG_LEN(sizeof i); memcpy(WSA_CMSG_DATA(h), &i, sizeof i);
        if (WSASendMsg(s, &m, 0, &sent, 0, 0) == 0) return (int)sent;
    }
    return sendto(s, p, n, 0, (const struct sockaddr*)to, sizeof *to);      /* also if that address is no longer ours */
}
int udp_receive(Socket s, void* p, int room, struct sockaddr_in* from, uint32_t* at) {
    int size = sizeof *from;
    *at = 0;
    if (receive == 0) return recvfrom(s, p, room, 0, (struct sockaddr*)from, &size);
    union { char room[128]; WSACMSGHDR align; } c;
    WSABUF b = {(ULONG)room, p}; DWORD n = 0;
    WSAMSG m = {(struct sockaddr*)from, sizeof *from, &b, 1, {sizeof c.room, c.room}, 0};
    if (receive(s, &m, &n, 0, 0)) return -1;
    for (WSACMSGHDR* h = WSA_CMSG_FIRSTHDR(&m); h; h = WSA_CMSG_NXTHDR(&m, h)) if (h->cmsg_level == IPPROTO_IP && h->cmsg_type == IP_PKTINFO) { struct in_pktinfo i; memcpy(&i, WSA_CMSG_DATA(h), sizeof i); *at = i.ipi_addr.s_addr; }
    return (int)n;
}
#else
/* A packet for everyone was sent to no address of ours; then it is that of the connection it came in by. */
static uint32_t own_address(uint32_t a, unsigned int interface) {
    static uint32_t asked, answer; static unsigned int asked_by;
    if (a == asked && interface == asked_by && answer) return answer;
    struct ifaddrs* all; uint32_t there = 0;
    if (getifaddrs(&all)) return 0;
    for (struct ifaddrs* i = all; i; i = i->ifa_next) if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET) {
        uint32_t own = ((struct sockaddr_in*)i->ifa_addr)->sin_addr.s_addr;
        if (own == a) { there = a; break; }
        if (there == 0 && if_nametoindex(i->ifa_name) == interface) there = own;
    }
    freeifaddrs(all);
    asked = a; asked_by = interface;
    return answer = there;
}
void udp_prepare(Socket s) { int yes = 1; setsockopt(s, IPPROTO_IP, IP_RECVPKTINFO, &yes, sizeof yes); }
int udp_send(Socket s, uint32_t from, const struct sockaddr_in* to, const void* p, int n) {
    if (ours(from)) {
        union { char room[CMSG_SPACE(sizeof(struct in_pktinfo))]; struct cmsghdr align; } c = {0};
        struct iovec b = {(void*)p, (size_t)n};
        struct msghdr m = {.msg_name = (void*)to, .msg_namelen = sizeof *to, .msg_iov = &b, .msg_iovlen = 1, .msg_control = c.room, .msg_controllen = sizeof c.room};
        struct cmsghdr* h = CMSG_FIRSTHDR(&m);
        struct in_pktinfo i = {0};
        i.ipi_spec_dst.s_addr = from;
        h->cmsg_level = IPPROTO_IP; h->cmsg_type = IP_PKTINFO; h->cmsg_len = CMSG_LEN(sizeof i); memcpy(CMSG_DATA(h), &i, sizeof i);
        ssize_t sent = sendmsg(s, &m, 0);
        if (sent >= 0) return (int)sent;
    }
    return (int)sendto(s, p, (size_t)n, 0, (const struct sockaddr*)to, sizeof *to);      /* also if that address is no longer ours */
}
int udp_receive(Socket s, void* p, int room, struct sockaddr_in* from, uint32_t* at) {
    union { char room[128]; struct cmsghdr align; } c;
    struct iovec b = {p, (size_t)room};
    struct msghdr m = {.msg_name = from, .msg_namelen = sizeof *from, .msg_iov = &b, .msg_iovlen = 1, .msg_control = c.room, .msg_controllen = sizeof c.room};
    *at = 0;
    ssize_t n = recvmsg(s, &m, 0);
    if (n < 0) return -1;
    for (struct cmsghdr* h = CMSG_FIRSTHDR(&m); h; h = CMSG_NXTHDR(&m, h)) if (h->cmsg_level == IPPROTO_IP && h->cmsg_type == IP_PKTINFO) {
        struct in_pktinfo i; memcpy(&i, CMSG_DATA(h), sizeof i);
        *at = own_address(i.ipi_addr.s_addr, i.ipi_ifindex);
    }
    return (int)n;
}
#endif
