/* waypoints.c: Konquest's fast travel */
#ifndef WAYPOINTS_H
#define WAYPOINTS_H
struct MkPtr;
enum { WAYPOINT_ROOM = 40 };
typedef struct Waypoint { int region; float x, y, z, angle; const char* name; } Waypoint;
extern const Waypoint waypoints[];
extern const int waypoint_count;
int waypoints_on(void), waypoint_found(int i);
void waypoints_load(void);          /* with the realm */
void waypoints_collide(int tile, struct MkPtr** list);
void waypoints_tick(void);          /* each tick that he may walk about */
int waypoints_press(void);
/* The map: opened, a picture for each waypoint, all of them there; then each tick what to do: 0 nothing, another realm to show, or one of these */
enum { WAYPOINTS_CLOSE = -1, WAYPOINTS_GO = -2 };
struct ScreenObj;
void waypoints_map_open(void), waypoints_map_add(int i, struct ScreenObj* picture), waypoints_map_drawn(int region, int left), waypoints_map_close(int go);
int waypoints_map_step(int port), waypoints_chosen(void);       /* -1: none */
const char* waypoints_map_name(int region);
void waypoint_stand(int i, float at[4]);        /* where he stands before it, and which way he looks */
void waypoints_set_out(int to);     /* for another realm */
int waypoints_arriving(void);
#endif
