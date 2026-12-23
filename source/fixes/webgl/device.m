#include "events.h"
#import <Foundation/Foundation.h>
#include <objc/runtime.h>
#include <stdarg.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>

static void webglLog(const char *format, ...)
{
    int fd = open("/dev/console", O_WRONLY | O_NOCTTY | O_CLOEXEC);
    if (fd < 0) return;
    va_list args;
    va_start(args, format);
    vdprintf(fd, format, args);
    va_end(args);
    close(fd);
}

#define LOG(...) webglLog("mi8-webgl: " __VA_ARGS__)
#include "../metal/mi8-device.h"

__attribute__((constructor))
static void prepareWebGLDevice(void)
{
    @autoreleasepool {
        NSBundle *bundle = [NSBundle mainBundle];
        if (![bundle.bundleIdentifier isEqualToString:@"com.apple.WebKit.GPU"] &&
            ![bundle.bundlePath hasSuffix:@"/WebKit.framework/XPCServices/com.apple.WebKit.GPU.xpc"]) {
            LOG("unmatched GPU bundle, skipping\n");
            return;
        }
        LOG("checking default Metal device\n");
        @try {
            id<MTLDevice> device = mi8Device();
            if (!device) {
                webglEvent(WG_NO_DEVICE);
                LOG("no default Metal device after registration\n");
                return;
            }
            webglEvent(WG_DEVICE);
            LOG("device=%s\n", class_getName([device class]));
        } @catch (NSException *exception) {
            webglEvent(WG_REGISTRATION_EXCEPTION);
            LOG("device registration exception %s\n", exception.name.UTF8String);
        }
    }
}
