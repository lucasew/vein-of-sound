#if __has_include(<Cocoa/Cocoa.h>)
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#import <objc/runtime.h>
#include <stdatomic.h>

static atomic_int glass_seen = 1;

static void look_again(void) {
    int seen = 0;
    for (NSWindow *w in NSApp.windows) {
        if (w.occlusionState & NSWindowOcclusionStateVisible) seen = 1;
    }
    atomic_store(&glass_seen, seen);
}

static void (*set_count)(id, SEL, NSUInteger);

static void set_two(id layer, SEL name, NSUInteger count) { set_count(layer, name, MIN(count, 2)); }

static void spare_buffers(void) {
    Method m = class_getInstanceMethod(CAMetalLayer.class, @selector(setMaximumDrawableCount:));
    if (!m || set_count) return;
    set_count = (void (*)(id, SEL, NSUInteger))method_getImplementation(m);
    method_setImplementation(m, (IMP)set_two);
}

void bym_glass_settle(void) {
    @autoreleasepool {
        spare_buffers();
        [NSNotificationCenter.defaultCenter addObserverForName:NSWindowDidChangeOcclusionStateNotification
                                                       object:nil
                                                        queue:NSOperationQueue.mainQueue
                                                   usingBlock:^(NSNotification *note) {
                                                       (void)note;
                                                       look_again();
                                                   }];
    }
}

void bym_glass_keep_title_bar(void) {}

int bym_glass_seen(void) { return atomic_load(&glass_seen); }

#else
/* Cross build with the pure-FFI AppKit host: no Metal layer to tune. */
void bym_glass_settle(void) {}

void bym_glass_keep_title_bar(void) {}

int bym_glass_seen(void) { return 1; }
#endif
