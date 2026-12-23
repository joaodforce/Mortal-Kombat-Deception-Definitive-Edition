/* Only for the iPhone and iPad simulators, never in an app for a device. SDL's GPU interface wants a graphics chip of Apple's third
   family; the simulator says it has the second, but does what this game needs. So it claims to be newer. */
#import <Metal/Metal.h>
#import <objc/runtime.h>
#include <TargetConditionals.h>
#if !TARGET_OS_SIMULATOR
#error only for the simulator
#endif
__attribute__((constructor)) static void claim(void) {
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        Method m = device ? class_getInstanceMethod(object_getClass(device), @selector(supportsFamily:)) : 0;
        if (m) method_setImplementation(m, imp_implementationWithBlock(^BOOL(id self, NSInteger family) { return family <= MTLGPUFamilyApple3 || family == MTLGPUFamilyCommon1; }));
    }
}
