#ifndef MKD_DOOR_H
#define MKD_DOOR_H
/* Asks the router to let the other player's packets in, for as long as someone hosts. Runs beside the game. */
enum { DOOR_SHUT, DOOR_ASKING, DOOR_OPEN, DOOR_NO, DOOR_SHARED };        /* NO: the router does not do this; SHARED: the provider puts many homes behind one address, so no router setting helps */
void door_open(int port);       /* UDP */
void door_close(void);          /* and the router is told, a moment later */
void door_wait(void);           /* before the program ends: until the router was told */
int door_state(void);
int door_address(char out[16]); /* as the internet sees this home; 0: not known */
#endif
