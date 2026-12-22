#ifndef MKD_SNAPSHOT_H
#define MKD_SNAPSHOT_H
/* Both only while no process of the game is running. */
enum { SNAPSHOT_MATCH, SNAPSHOT_CLEAN, SNAPSHOTS };     /* the start of this match, and before any menu or arena */
void snapshot_take(int which);
int snapshot_restore(int which);
#endif
