#ifndef MKD_UDP_H
#define MKD_UDP_H
#include <stdint.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Socket;
#define NO_SOCKET INVALID_SOCKET
#else
#include <netinet/in.h>
#include <sys/socket.h>
typedef int Socket;
#define NO_SOCKET (-1)
#endif
/* A computer can be on a network twice, such as by cable and by Wi-Fi. Left to itself the system answers from either address, and a
   firewall at the other end drops an answer from one that was not asked. So each packet comes with the address of ours it was sent
   to, and can be sent from that one. The address is as in sin_addr; 0 leaves it to the system. */
void udp_prepare(Socket s);
int udp_send(Socket s, uint32_t from, const struct sockaddr_in* to, const void* p, int n);
int udp_receive(Socket s, void* p, int room, struct sockaddr_in* from, uint32_t* at);      /* as recvfrom */
#endif
