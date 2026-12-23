/* iCloud's small store for an app's settings, up to 1 MB. It belongs to the player's Apple account, is there without a
   connection, and passes changes on by itself. Only in builds made with MKD_ICLOUD=1, because the app must be signed for it.
   No classes of our own here: snapshot.c puts back the segment they would be in. */
#import <Foundation/Foundation.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#include "host_data.h"
#include "cloud.h"

static SDL_AtomicInt news;
static void* watching;
/* MKD_ICLOUD_TEST=1: names of their own, so that a test and the player's profiles never meet */
static NSString* named(const char* name) { return [(SDL_getenv("MKD_ICLOUD_TEST") ? @"test." : @"") stringByAppendingString:@(name)]; }

int icloud_start(void) {
    @autoreleasepool {
        NSUbiquitousKeyValueStore* store = NSUbiquitousKeyValueStore.defaultStore;
        if (store == nil) return 0;
        id watch = [NSNotificationCenter.defaultCenter addObserverForName:NSUbiquitousKeyValueStoreDidChangeExternallyNotification object:store queue:nil usingBlock:^(NSNotification* what) {
            int why = [what.userInfo[NSUbiquitousKeyValueStoreChangeReasonKey] intValue];
            if (why == NSUbiquitousKeyValueStoreQuotaViolationChange) fprintf(stderr, "iCloud has no room for the saves\n");
            else SDL_SetAtomicInt(&news, 1);
        }];
        watching = (void*)CFBridgingRetain(watch);
        const char* test = SDL_getenv("MKD_ICLOUD_TEST");
        if (test && !strcmp(test, "clear")) {       /* what tests left behind, on all devices */
            for (NSString* name in store.dictionaryRepresentation) if ([name hasPrefix:@"test."]) [store removeObjectForKey:name];
#if TARGET_OS_TV
            for (NSString* name in @[@"profiles", @"profiles before", @"profiles alone", @"sync"]) [NSUserDefaults.standardUserDefaults removeObjectForKey:[@"test " stringByAppendingString:name]];
#endif
            [store synchronize];
            return 0;
        }
        if (![store synchronize]) fprintf(stderr, "this copy of the game is not signed for iCloud; saves stay on this device\n");
        SDL_SetAtomicInt(&news, 1);
        return 1;
    }
}

void icloud_stop(void) {
    @autoreleasepool {
        if (watching) [NSNotificationCenter.defaultCenter removeObserver:CFBridgingRelease(watching)];
        watching = 0;
    }
}

int icloud_news(void) { return SDL_SetAtomicInt(&news, 0); }

void icloud_put(const char* name, const void* data, size_t size) {
    @autoreleasepool {
        NSData* packed = [[NSData dataWithBytes:data length:size] compressedDataUsingAlgorithm:NSDataCompressionAlgorithmZlib error:nil];
        if (packed == nil) return;
        [NSUbiquitousKeyValueStore.defaultStore setData:packed forKey:named(name)];
        [NSUbiquitousKeyValueStore.defaultStore synchronize];
    }
}

void icloud_each(void (*with)(const void* data, size_t size)) {
    @autoreleasepool {
        NSDictionary* all = NSUbiquitousKeyValueStore.defaultStore.dictionaryRepresentation;
        for (NSString* name in all) {
            NSData* packed = all[name];
            if (![name hasPrefix:named("saves.")] || ![packed isKindOfClass:NSData.class]) continue;
            NSData* data = [packed decompressedDataUsingAlgorithm:NSDataCompressionAlgorithmZlib error:nil];
            if (data) with(data.bytes, data.length);
        }
    }
}
