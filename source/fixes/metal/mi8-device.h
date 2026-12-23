/* Scoped to this port's iOS 16.5 test image. The two constants are taken at
 * build time from the paired upstream triangle_app.m. Do not register twice. */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <string.h>
#include "metal-version.h"
@interface NSObject (Mi8Accelerator)
-(instancetype)initWithAcceleratorPort:(mach_port_t)port;
@end
static id<MTLDevice> mi8Device(void) {
    id<MTLDevice> system = MTLCreateSystemDefaultDevice();
    if (system) return system;
    NSDictionary *os=[NSDictionary dictionaryWithContentsOfFile:@"/System/Library/CoreServices/SystemVersion.plist"];
    if (![os[@"ProductBuildVersion"] isEqualToString:@"20F66"]) {
        LOG("unmatched OS build, skipping registration\n");return nil;
    }
    void *io=dlopen("/System/Library/Frameworks/IOKit.framework/IOKit",RTLD_NOW);
    if(!io)return nil;
    void *(*matching)(const char *)=dlsym(io,"IOServiceMatching");
    mach_port_t (*get)(mach_port_t,void *)=dlsym(io,"IOServiceGetMatchingService");
    if(!get||!matching)return nil;
    mach_port_t svc=get(0,matching("IOAcceleratorES"));
    if(!svc||!get(0,matching("RedwoodGPU")))return nil;
    NSBundle *b=[NSBundle bundleWithPath:@"/redwood/lib/RedwoodMetal.bundle"];
    if(![b loadAndReturnError:nil])return nil;
    Class c=b.principalClass;
    if(![c instancesRespondToSelector:@selector(initWithAcceleratorPort:)])return nil;
    id<MTLDevice> dev=[[c alloc] initWithAcceleratorPort:svc];
    if(!dev)return nil;
    Dl_info info={0},addInfo={0};
    uintptr_t slide=(uintptr_t)&MTLCreateSystemDefaultDevice-MTL_CREATE_DEVICE_UNSLID;
    void (*add)(id)=(void (*)(id))(slide+MTL_ADD_DEVICE_UNSLID);
    if(!dladdr((void *)&MTLCreateSystemDefaultDevice,&info) || !dladdr((void *)add,&addInfo) ||
       info.dli_fbase!=addInfo.dli_fbase || !strstr(info.dli_fname,"/Metal.framework/Metal") ||
       (slide & 0x3fff)) { LOG("Metal image mismatch\n");return nil; }
    if(!MTLCreateSystemDefaultDevice())add(dev);
    system=MTLCreateSystemDefaultDevice();
    LOG("registered=%d\n",system==dev);
    return system;
}
