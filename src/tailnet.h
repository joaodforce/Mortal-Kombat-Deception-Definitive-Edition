#ifndef MKD_TAILNET_H
#define MKD_TAILNET_H
#include <stdint.h>
/* Tailscale inside the game (tailnet/main.go, a program of its own next to this one): two players with it reach each other over the
   internet without opening a port at the router. It runs only while the MK ONLINE page or a match is up. */
enum { TAILNET_NONE /* not here */, TAILNET_OFF /* not signed in */, TAILNET_STARTING, TAILNET_ASKING /* the page to sign in at is known */, TAILNET_ON, TAILNET_FAILED, TAILNET_PORT = 26004 };
void tailnet_start(int sign_in);        /* sign_in: also when this computer never signed in; it opens the page in the browser */
void tailnet_step(void);                /* now and then */
int tailnet_state(void);
int tailnet_address(char out[16]);      /* ours; 0 unless it is on */
int tailnet_door(void);                 /* the port on this computer that its packets go through; 0 unless it is on */
int tailnet_is(uint32_t address);       /* in network order: an address of Tailscale's */
void tailnet_page(void);                /* opens the page to sign in at again */
void tailnet_sign_out(void);
void tailnet_end(void);
#endif
