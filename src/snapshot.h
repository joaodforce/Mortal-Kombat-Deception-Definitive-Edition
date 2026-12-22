#ifndef MKD_SNAPSHOT_H
#define MKD_SNAPSHOT_H
/* Both only while no process of the game is running. */
void snapshot_take(void);
int snapshot_restore(void);
#endif
