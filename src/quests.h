/* quests.c: the page of Konquest's quests */
#ifndef QUESTS_H
#define QUESTS_H
#ifdef __cplusplus
extern "C" {
#endif
int quests_up(void);
void quests_open(int region, int on_map);       /* region -1: where he is */
void quests_shut(void);
#ifdef __cplusplus
}
#endif
#endif
