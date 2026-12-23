#import <objc/runtime.h>

// VectorKit's AIR library exceeds the system image's 2 MiB selection limit.
typedef id (*LibraryFactory)(id, SEL, NSBundle *, NSError **) __attribute__((ns_returns_retained));
static LibraryFactory originalLibrary;
static id __attribute__((ns_returns_retained)) loadLibrary(id device, SEL selector, NSBundle *bundle, NSError **error) {
    LOG("library request %s\n", bundle.bundlePath.UTF8String ?: "nil");
    if ([bundle.bundlePath.lastPathComponent isEqualToString:@"VectorKit.framework"]) {
        NSURL *url = [NSURL fileURLWithPath:@"/redwood/lib/VectorKit.metallib"];
        NSError *failure = nil;
        id library = [(id<MTLDevice>)device newLibraryWithURL:url error:&failure];
        LOG("VectorKit AIR loaded=%d error=%s\n", library != nil,
            failure.localizedDescription.UTF8String ?: "none");
        if (!library && error) *error = failure;
        return library;
    }
    return originalLibrary(device, selector, bundle, error);
}

static void installLibraryFallback(id device) {
    if (!device || strcmp(getprogname(), "Maps")) return;
    Class driver = object_getClass(device);
    SEL selector = @selector(newDefaultLibraryWithBundle:error:);
    Method method = class_getInstanceMethod(driver, selector);
    if (!method || (strcmp(class_getName(driver), "RedwoodMetalDevice") &&
                    strcmp(class_getName(driver), "HakiosMetalDevice"))) return;
    originalLibrary = (LibraryFactory)method_getImplementation(method);
    class_replaceMethod(driver, selector, (IMP)loadLibrary, method_getTypeEncoding(method));
    LOG("VectorKit library fallback installed\n");
}



