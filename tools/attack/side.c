/* net.c for one of the two players in attack.c: SIDE is host_ or guest_. Its packets go through attack.c instead of the network. */
#define JOIN2(a, b) a##b
#define JOIN(a, b) JOIN2(a, b)
#define N(x) JOIN(SIDE, x)
#define net_host N(net_host)
#define net_port N(net_port)
#define net_invite N(net_invite)
#define net_join N(net_join)
#define net_look N(net_look)
#define net_found N(net_found)
#define net_join_found N(net_join_found)
#define net_close N(net_close)
#define net_state N(net_state)
#define net_greeting N(net_greeting)
#define net_receive N(net_receive)
#define net_send N(net_send)
#define net_heard N(net_heard)
#define net_ns N(net_ns)
#define net_ms N(net_ms)
#define net_own_address N(net_own_address)
#define net_tailscale_address N(net_tailscale_address)
#define online_answer N(online_answer)
#define online_answered N(online_answered)
#include <sys/types.h>
#include <sys/socket.h>
extern ssize_t test_send(int host, const void* p, size_t n);
extern ssize_t test_receive(int host, void* p, size_t n, struct sockaddr* from);
#include "../../src/udp.h"
#define udp_prepare(s) (void)(s)
#define udp_send(s, from, to, p, n) test_send(IS_HOST, p, n)
#define udp_receive(s, p, n, from, at) (int)test_receive(IS_HOST, p, n, (struct sockaddr*)(from))
#include "../../src/tailnet.h"
#define tailnet_door() 0
#define tailnet_is(a) 0
#include "../../src/net.c"
