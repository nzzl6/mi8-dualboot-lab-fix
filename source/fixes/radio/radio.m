#import <Foundation/Foundation.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
extern CFStringRef readName(CFTypeRef, CFStringEncoding *) __asm__("_SCDynamicStoreCopyComputerName");
extern CFTypeRef openPrefs(CFAllocatorRef, CFStringRef, CFStringRef) __asm__("_SCPreferencesCreate");
extern Boolean setName(CFTypeRef, CFStringRef, CFStringEncoding) __asm__("_SCPreferencesSetComputerName");
extern Boolean commit(CFTypeRef) __asm__("_SCPreferencesCommitChanges");
extern Boolean apply(CFTypeRef) __asm__("_SCPreferencesApplyChanges");

static void bluetoothGroups(void) {
    NSFileManager *fm = NSFileManager.defaultManager;
    NSString *base = @"/private/var/containers/Shared/SystemGroup";
    unsigned found = 0, changed = 0;
    for (NSString *item in [fm contentsOfDirectoryAtPath:base error:nil]) {
        NSString *dir = [base stringByAppendingPathComponent:item];
        struct stat st;
        if (lstat(dir.fileSystemRepresentation,&st) || !S_ISDIR(st.st_mode)) continue;
        NSDictionary *meta = [NSDictionary dictionaryWithContentsOfFile:[dir stringByAppendingPathComponent:@".com.apple.mobile_container_manager.metadata.plist"]];
        NSString *ident = meta[@"MCMMetadataIdentifier"];
        if (![ident isKindOfClass:NSString.class] ||
            ![ident.lowercaseString hasPrefix:@"systemgroup.com.apple.bluetooth"]) continue;
        found++;
        for (NSString *sub in @[@"", @"Library", @"Library/Preferences", @"Library/Databases"]) {
            NSString *path = sub.length ? [dir stringByAppendingPathComponent:sub] : dir;
            if (!lstat(path.fileSystemRepresentation,&st) && S_ISDIR(st.st_mode) && st.st_uid==0 &&
                !lchown(path.fileSystemRepresentation,501,501)) changed++;
        }
    }
    printf("mi8-radio: Bluetooth groups=%u directories adjusted=%u\n",found,changed);
}

int main(void) {
    @autoreleasepool {
        setbuf(stdout,NULL);
        printf("mi8-radio: uid=%d BT HAL present=%d\n",getuid(),
               access("/System/Library/Audio/Plug-Ins/HAL/BTAudioHALPlugin.driver/BTAudioHALPlugin",R_OK)==0);
        bluetoothGroups();
        for (int i=0; i<6; i++) {
            sleep(3);
            CFStringRef current=readName(NULL,NULL);
            if (current && CFStringGetLength(current)) {
                CFRelease(current);
                printf("mi8-radio: computer name available\n");
                break;
            }
            if (current) CFRelease(current);
            if (!i) continue;
            NSDictionary *p=[NSDictionary dictionaryWithContentsOfFile:@"/private/var/preferences/SystemConfiguration/preferences.plist"];
            NSString *name=p[@"System"][@"System"][@"ComputerName"];
            if (![name isKindOfClass:NSString.class] || !name.length) name=@"iPhone";
            CFTypeRef prefs=openPrefs(NULL,CFSTR("Mi8Radio"),NULL);
            if (!prefs) continue;
            int ok=setName(prefs,(__bridge CFStringRef)name,kCFStringEncodingUTF8) && commit(prefs) && apply(prefs);
            CFRelease(prefs);
            printf("mi8-radio: computer name applied=%d\n",ok);
        }
        bluetoothGroups();
    }
    return 0;
}
