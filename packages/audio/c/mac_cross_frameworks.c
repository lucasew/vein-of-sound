/* Cross builds link without Apple framework tbd stubs; load them globally so
   undefined framework symbols in the other C objects resolve at call time. */
#if !__has_include(<AudioToolbox/AudioToolbox.h>)
#include <dlfcn.h>

static void bym_open_framework(const char *path) {
    dlopen(path, RTLD_NOW | RTLD_GLOBAL);
}

__attribute__((constructor))
static void bym_load_mac_frameworks(void) {
    bym_open_framework("/System/Library/Frameworks/AppKit.framework/AppKit");
    bym_open_framework("/System/Library/Frameworks/Foundation.framework/Foundation");
    bym_open_framework("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation");
    bym_open_framework("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics");
    bym_open_framework("/System/Library/Frameworks/CoreText.framework/CoreText");
    bym_open_framework("/System/Library/Frameworks/QuartzCore.framework/QuartzCore");
    bym_open_framework("/System/Library/Frameworks/MediaPlayer.framework/MediaPlayer");
    bym_open_framework("/System/Library/Frameworks/JavaScriptCore.framework/JavaScriptCore");
    bym_open_framework("/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox");
    bym_open_framework("/System/Library/Frameworks/CoreAudio.framework/CoreAudio");
    bym_open_framework("/System/Library/Frameworks/Security.framework/Security");
}
#endif
