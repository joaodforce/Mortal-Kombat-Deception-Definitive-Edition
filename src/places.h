/* What a menu's part does on a wide screen: screens.cpp decides, sprites.c does it. */
enum { PLACE_LEFT = 1, PLACE_RIGHT = 2,     /* it stands at that edge; so do the parts inside it */
    PLACE_SHADE = 4, PLACE_TILES = 8, PLACE_MIRROR = 16,        /* how it goes on to the sides */
    PLACE_STRIP = 32,           /* not needed there; with PLACE_MIRROR: only while it is at the side */
    PLACE_LEADS = 64, PLACE_FOLLOWS = 128,         /* the second takes the colour of the first */
    PLACE_NOT_LEFT = 256, PLACE_NOT_RIGHT = 512 };      /* no mirror on that side: another picture is there already */
