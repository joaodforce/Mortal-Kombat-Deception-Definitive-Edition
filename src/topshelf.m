/* Whether the Apple TV's home screen shows the game's shortcuts. The extension that shows them (apple-tv/shelf/) is a program
   of its own and cannot read the game's settings, so the choice goes where both can look: the app's part of the keychain.
   An app group would do too, but would have to be registered with Apple. No item there means that they are shown.
   No classes of our own here: snapshot.c puts back the segment they would be in. */
#import <Foundation/Foundation.h>
#import <Security/Security.h>
#import <TVServices/TVServices.h>
#import <AVFoundation/AVFoundation.h>
#include <stdio.h>

/* Asked for every picture, but the television seldom changes. */
int tv_has_hdr(void) {
    static int has, wait;
    if (wait-- <= 0) @autoreleasepool { has = AVPlayer.eligibleForHDRPlayback; wait = 300; }
    return has;
}

void shelf_shown(int shown) {
    @autoreleasepool {
        NSDictionary* item = @{(id)kSecClass: (id)kSecClassGenericPassword, (id)kSecAttrService: @"top shelf", (id)kSecAttrAccount: @"hidden"};
        OSStatus found = SecItemCopyMatching((CFDictionaryRef)item, 0), status;
        if (found != errSecSuccess && found != errSecItemNotFound) { fprintf(stderr, "the Top Shelf's setting cannot be read (%d)\n", (int)found); return; }
        if (shown == (found == errSecItemNotFound)) return;
        if (shown) status = SecItemDelete((CFDictionaryRef)item);
        else {
            NSMutableDictionary* add = [item mutableCopy];
            add[(id)kSecValueData] = [NSData dataWithBytes:"1" length:1];
            add[(id)kSecAttrAccessible] = (id)kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly;
            status = SecItemAdd((CFDictionaryRef)add, 0);
        }
        if (status != errSecSuccess) { fprintf(stderr, "the Top Shelf's setting cannot be written (%d)\n", (int)status); return; }
        [TVTopShelfContentProvider topShelfContentDidChange];
    }
}
