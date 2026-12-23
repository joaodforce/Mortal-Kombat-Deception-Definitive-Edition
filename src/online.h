#ifndef MKD_ONLINE_H
#define MKD_ONLINE_H
/* Two players' games as one, over net.h. */
enum { ONLINE_VERSUS, ONLINE_PUZZLE, ONLINE_CHESS, ONLINE_MODES };
int online_host(int mode, const char* name);            /* 0: not possible, online_said() tells why */
int online_join(const char* invite, const char* name);  /* an invite, or 0 for the first one found on the local network, once there is one */
void online_leave(void);
int online_on(void);            /* 1 while the two play; then every tick is made by online_step */
int online_busy(void);          /* also while one waits for the other */
void online_wait(void);         /* once per picture while online_busy and not online_on */
int online_step(unsigned int buttons);      /* with what the player here holds; 0: no tick now, the other one is behind */
const char* online_said(void);  /* why the last match ended or did not begin; 0: nothing to say */
void online_report(void);

/* main.c: one tick with both players' buttons */
extern void online_tick(const unsigned int buttons[2]);

/* flow.c: the game's side */
typedef struct OnlineRules { unsigned char rounds, puzzle_rounds, seconds, damage, blood, traps, extras, dark; } OnlineRules;
void flow_rules(OnlineRules* r);                /* as set here */
int flow_rules_good(const OnlineRules* r);      /* could these have been set in the menu? */
void flow_online(int mode, const OnlineRules* r, unsigned int seed);
void flow_online_over(void);
int flow_online_left(void);     /* a player chose to leave for the main menu, or the like */
int flow_moving(void);          /* the next tick begins with another screen */
int flow_can_guess(void);       /* going back is cheap here and changes nothing outside the game: a fight, not a menu */
void save_shut(int on);         /* savefile.c: nothing is read or written meanwhile */
#endif
