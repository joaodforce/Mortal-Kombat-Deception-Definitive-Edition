#ifndef MKD_PROFILES_H
#define MKD_PROFILES_H
#include "game/plyrprofile.h"
/* Which profile player one goes on with (profiles.c) */
void profiles_chosen(void);             /* player one's was loaded, by hand or by itself */
void profiles_none(void);               /* player one put it away */
int profiles_list_one(void);             /* is a single profile to be shown as a list? */
void profiles_at_menu(void);            /* the main menu begins: it is loaded again, or the default one at the first time */
int profiles_go_back(void);
int profile_is_default(int slot);
void profile_set_default(int slot, int on);
int profile_new(const char* name, int icon);     /* 0: there is no room, or it could not be saved */
#endif
