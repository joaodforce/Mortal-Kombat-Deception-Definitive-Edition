#import <AVFoundation/AVFoundation.h>

/* Whether the television has HDR. Asked for every picture, but it seldom changes. No classes of our own here: snapshot.c puts
   back the segment they would be in. */
int tv_has_hdr(void) {
    static int has, wait;
    if (wait-- <= 0) @autoreleasepool { has = AVPlayer.eligibleForHDRPlayback; wait = 300; }
    return has;
}
