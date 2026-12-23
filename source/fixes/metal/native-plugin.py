from pathlib import Path
import sys

events = Path(__file__).resolve().parents[1] / 'webgl/events.h'
src = Path('window-server/userland/src/HakiosMetalCA.m')
s = events.read_text().replace("#pragma once", "") + "\n" + src.read_text()
begin = s.index('/* (hakios) metal_m2v=1:')
end = s.index('hm_library_stand_ins();',begin)
s = s[:begin] + s[end:]
s = s.replace('_gpu = hakios_metal_open();', '''_gpu = hakios_metal_open();
    if (_gpu && (uint32_t)hakios_metal_gpu_id(_gpu) != 0x06030001) {
        hm_print("dipper: unexpected GPU, refusing submission\\n");
        return nil;
    }''')
gate = 'if (!all && (name == NULL || strcmp(name, "backboardd") != 0))'
assert s.count(gate) == 1

bootargs = 'char args[1024] = "";'
start = s.index('Boot-arg metal_all=1: all.')
end = s.index('if (!all', start)
gate_code = s[start:end]
assert gate_code.count(bootargs) == 1
gate_code = gate_code.replace(bootargs, 'char args[2048] = "";')
gate_code = gate_code.replace('sizeof(args) - 1', 'sizeof(args)')
s = s[:start] + gate_code + s[end:]
s = s.replace(gate, '''/* The launchd display name may be shorter than the executable name. */
        NSBundle *mainBundle = [NSBundle mainBundle];
        const BOOL webkitGPU =
            [[mainBundle bundleIdentifier] isEqualToString:@"com.apple.WebKit.GPU"] ||
            (name != NULL && strcmp(name, "com.apple.WebKit.GPU") == 0 &&
             [[[mainBundle bundleURL] path] hasSuffix:@"/WebKit.framework/XPCServices/com.apple.WebKit.GPU.xpc"]);
        BOOL webgl = NO;
        if (webkitGPU) {
            char webglArgs[2048] = "";
            size_t size = sizeof(webglArgs) - 1;
            if (sysctlbyname("kern.bootargs", webglArgs, &size, NULL, 0) == 0) {
                char *remaining = webglArgs;
                const char *arg;
                while ((arg = strsep(&remaining, " ")) != NULL) {
                    if (strcmp(arg, "metal_webgl=1") == 0) {
                        webgl = YES;
                        break;
                    }
                }
            }
        }
        if (webkitGPU) {
            HM_ONCE("WebKit.GPU requested Metal (metal_all=%d, metal_webgl=%d)\\n",
                    all, webgl);
        }
        _dipperWebGL = webgl;
        if (!all && !webgl &&
            (name == NULL || (strcmp(name, "backboardd") &&
                             strcmp(name, "metal35") && strcmp(name, "Maps"))))''')
# ANGLE queries iOS_GPUFamily3_v1 before creating a WebGL context.
device = '@interface HakiosMetalDevice : _MTLDevice {'
profile = '- (NSUInteger)featureProfile { return 1; }'
compile_call = 'id library = [super newLibraryWithSource:source options:options error:&mine];'
for anchor in (device, profile, compile_call):
    if s.count(anchor) != 1:
        raise RuntimeError(f'Unexpected Metal source layout: {anchor}')
s = s.replace(device, '''__attribute__((constructor))
static void dipper_log_webkit_load(void)
{
    const char *name = getprogname();
    if (name && (!strcmp(name, "GPU") || !strcmp(name, "com.apple.WebKit.GPU"))) {
        hm_print("WebGL: Metal bundle loaded in GPU process\\n");
    }
}

@interface _MTLDevice (DipperFeatureQuery)
- (BOOL)supportsFeatureSet:(MTLFeatureSet)set;
- (BOOL)supportsFamily:(MTLGPUFamily)family;
@end
''' + device + '\n    BOOL _dipperWebGL;')
s = s.replace(profile, profile + r'''

- (BOOL)supportsFeatureSet:(MTLFeatureSet)set
{
    BOOL inherited = [super supportsFeatureSet:set];
    if (!_dipperWebGL) return inherited;
    Dl_info caller = {0};
    dladdr(__builtin_return_address(0), &caller);
    const char *image = caller.dli_fname ? strrchr(caller.dli_fname, '/') : NULL;
    image = image ? image + 1 : "?";
    BOOL angle = strstr(image, "ANGLE") != NULL;
    static unsigned angleCount;
    if (angle && __atomic_fetch_add(&angleCount, 1, __ATOMIC_RELAXED) < 8) webglEvent(WG_ANGLE_SET);
    // sunfish's iOS 16 ANGLE compatibility range excludes Family4_v1 (11).
    BOOL result = inherited || set == MTLFeatureSet_iOS_GPUFamily3_v1 ||
                  (angle && (NSUInteger)set <= 14 && set != 11);
    static unsigned queries;
    if (__atomic_fetch_add(&queries, 1, __ATOMIC_RELAXED) < 48)
        hm_print("WebGL: %s featureSet=%lu inherited=%d result=%d\n",
                 image, (unsigned long)set, inherited, result);
    return result;
}

- (BOOL)supportsFamily:(MTLGPUFamily)family
{
    BOOL inherited = [super supportsFamily:family];
    if (!_dipperWebGL) return inherited;
    Dl_info caller = {0};
    dladdr(__builtin_return_address(0), &caller);
    if (!caller.dli_fname || !strstr(caller.dli_fname, "ANGLE")) return inherited;
    static unsigned familyCount;
    if (__atomic_fetch_add(&familyCount, 1, __ATOMIC_RELAXED) < 8) webglEvent(WG_ANGLE_FAMILY);
    BOOL result = inherited || family == MTLGPUFamilyApple3;
    static unsigned queries;
    if (__atomic_fetch_add(&queries, 1, __ATOMIC_RELAXED) < 32)
        hm_print("WebGL: ANGLE family=%lu inherited=%d result=%d\n",
                 (unsigned long)family, inherited, result);
    return result;
}
''')
s = s.replace(compile_call, compile_call + r'''
    if (_dipperWebGL) {
        static unsigned compileCount;
        if (__atomic_fetch_add(&compileCount, 1, __ATOMIC_RELAXED) < 16) webglEvent(library ? WG_MSL_OK : WG_MSL_FAILED);
        HM_ONCE("WebGL: first MSL compilation returned %s\n", library ? "library" : "nil");
    }''')
Path(sys.argv[1] if len(sys.argv) > 1 else 'MetalDipper.m').write_text(s)

