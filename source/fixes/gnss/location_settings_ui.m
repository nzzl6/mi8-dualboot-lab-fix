/* SPDX-License-Identifier: MIT */
/* Expose the available Dipper location provider to Apple's Privacy controller.
 * Native Preferences remains responsible for the specifiers, icons, settings
 * values, and application authorization. */
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static NSString *const privacyPath = @"/System/Library/PrivateFrameworks/Settings/PrivacySettingsUI.framework";
static void (*originalWillAppear)(id, SEL, BOOL);
static void (*originalUpdateVisibility)(id, SEL);

static void report(const char *format, ...)
{
    char line[384];
    va_list ap;
    va_start(ap, format);
    int n = vsnprintf(line, sizeof(line), format, ap);
    va_end(ap);
    if (n <= 0) return;
    int fd = open("/dev/console", O_WRONLY | O_NOCTTY | O_CLOEXEC);
    if (fd < 0) fd = STDERR_FILENO;
    (void)write(fd, line, (size_t)(n < (int)sizeof(line) ? n : (int)sizeof(line)-1));
    if (fd != STDERR_FILENO) close(fd);
}

static id locationAvailableObject(id self, SEL command)
{
    (void)self;
    (void)command;
    return @YES;
}

static BOOL locationAvailableBoolean(id self, SEL command)
{
    (void)self;
    (void)command;
    return YES;
}

static void privacyWillAppear(id self, SEL command, BOOL animated)
{
    originalWillAppear(self, command, animated);
    originalUpdateVisibility(self, NSSelectorFromString(@"updateLocationServicesVisibility"));
    report("mi8location-ui: native location visibility updated\n");
}

static void installPrivacyHook(void)
{
    @autoreleasepool {
        NSBundle *bundle = [NSBundle bundleWithPath:privacyPath];
        NSError *error = nil;
        if (![bundle loadAndReturnError:&error]) {
            report("mi8location-ui: framework load failed code=%ld\n", (long)error.code);
            return;
        }

        Class privacy = NSClassFromString(@"PUIPrivacyController");
        SEL cached = NSSelectorFromString(@"_cachedLocationServicesAvailableValue");
        SEL update = NSSelectorFromString(@"updateLocationServicesVisibility");
        SEL appear = NSSelectorFromString(@"viewWillAppear:");
        Method availability = class_getInstanceMethod(privacy, cached);
        Method visibility = class_getInstanceMethod(privacy, update);
        Method appearance = class_getInstanceMethod(privacy, appear);
        if (!privacy || !availability || !visibility || !appearance ||
            method_getNumberOfArguments(availability) != 2 ||
            method_getNumberOfArguments(visibility) != 2 ||
            method_getNumberOfArguments(appearance) != 3) {
            report("mi8location-ui: native availability contract unavailable\n");
            return;
        }

        char *result = method_copyReturnType(availability);
        IMP replacement = NULL;
        if (result && result[0] == '@') replacement = (IMP)locationAvailableObject;
        else if (result && (result[0] == 'B' || result[0] == 'c'))
            replacement = (IMP)locationAvailableBoolean;
        if (!replacement) {
            report("mi8location-ui: unsupported availability return type %s\n", result ?: "?");
            free(result);
            return;
        }
        report("mi8location-ui: native availability return type %s\n", result);
        free(result);

        if (!class_addMethod(privacy, cached, replacement, method_getTypeEncoding(availability)))
            class_replaceMethod(privacy, cached, replacement, method_getTypeEncoding(availability));
        originalWillAppear = (void (*)(id, SEL, BOOL))method_getImplementation(appearance);
        originalUpdateVisibility = (void (*)(id, SEL))method_getImplementation(visibility);
        if (!class_addMethod(privacy, appear, (IMP)privacyWillAppear, method_getTypeEncoding(appearance)))
            class_replaceMethod(privacy, appear, (IMP)privacyWillAppear, method_getTypeEncoding(appearance));
        report("mi8location-ui: native availability hook installed\n");
    }
}

__attribute__((constructor)) static void location_ui_start(void)
{
    const char *name = getprogname();
    if (!name || strcmp(name, "Preferences")) return;
    dispatch_async(dispatch_get_main_queue(), ^{ installPrivacyHook(); });
}
