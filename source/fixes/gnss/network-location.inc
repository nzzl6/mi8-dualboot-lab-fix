/* Wi-Fi/beaconDB fallback with a single CoreLocation publishing session.
 * Live GNSS samples arrive on a local, root-only datagram socket. */
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <math.h>
#include "location-policy.h"

struct mi8_live { double lat, lon, accuracy, uptime; };
static struct sockaddr_un liveAddress(void) {
    struct sockaddr_un a={.sun_family=AF_UNIX,.sun_len=sizeof(struct sockaddr_un)};
    strlcpy(a.sun_path,"/private/var/run/mi8-position.sock",sizeof(a.sun_path));
    return a;
}
static BOOL sendLive(struct observation fix, double now) {
    struct mi8_live v={fix.latitude,fix.longitude,MAX(10.,10*fix.hdop),now};
    struct sockaddr_un a=liveAddress();
    int fd=socket(AF_UNIX,SOCK_DGRAM,0);
    if(fd<0)return NO;
    ssize_t n=sendto(fd,&v,sizeof(v),MSG_DONTWAIT,(struct sockaddr *)&a,sizeof(a));
    close(fd);
    return n==sizeof(v);
}
static BOOL wifiConnected(void) {
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list)) return NO;
    BOOL connected = NO;
    for (struct ifaddrs *p = list; p; p = p->ifa_next) {
        if (!p->ifa_addr || strcmp(p->ifa_name, "en0") ||
            !(p->ifa_flags & IFF_UP) || !(p->ifa_flags & IFF_RUNNING)) continue;
        if (p->ifa_addr->sa_family == AF_INET) {
            uint32_t address = ntohl(((struct sockaddr_in *)p->ifa_addr)->sin_addr.s_addr);
            if (address && (address >> 24) != 127 && (address >> 16) != 0xa9fe) connected = YES;
        } else if (p->ifa_addr->sa_family == AF_INET6) {
            struct in6_addr address = ((struct sockaddr_in6 *)p->ifa_addr)->sin6_addr;
            if (!IN6_IS_ADDR_LINKLOCAL(&address) && !IN6_IS_ADDR_UNSPECIFIED(&address) &&
                !IN6_IS_ADDR_LOOPBACK(&address)) connected = YES;
        }
    }
    freeifaddrs(list);
    return connected;
}
static NSArray *wifiSignals(void) {
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if(fd<0)return @[];
    NSMutableDictionary *unique=[NSMutableDictionary dictionary];
    for(int i=0;i<128;i++){
        struct {uint8_t mac[6];int16_t dbm;uint32_t age;} b={0};
        struct {char name[16];int32_t type,index;uint32_t len;void *data;} req={"en0",0x4d38,i,sizeof(b),&b};
        _Static_assert(sizeof(req)==40,"Apple80211 ABI");
        if(ioctl(fd,0xc02869c9u,&req)<0){
            if(!i)fprintf(stderr,"mi8-net: scan errno=%d\n",errno);
            break;
        }
        const uint8_t *m=b.mac;
        if((m[0]&3)||!(m[0]|m[1]|m[2]|m[3]|m[4]|m[5])||b.dbm>=0||b.dbm< -100||b.age>60000)continue;
        NSString *mac=[NSString stringWithFormat:@"%02x:%02x:%02x:%02x:%02x:%02x",m[0],m[1],m[2],m[3],m[4],m[5]];
        if(!unique[mac] || [unique[mac][@"signalStrength"] intValue]<b.dbm)
            unique[mac]=@{@"macAddress":mac,@"signalStrength":@(b.dbm),@"age":@(b.age)};
    }
    close(fd);
    NSArray *sorted=[unique.allValues sortedArrayUsingDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"signalStrength" ascending:NO]]];
    return [sorted subarrayWithRange:NSMakeRange(0,MIN(12,sorted.count))];
}
static void requestWifiScan(void) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return;
    struct {char name[16]; int32_t type,index; uint32_t len; void *data;} req =
        {"en0", 0x4d39, 0, 0, NULL};
    if (ioctl(fd, 0xc02869c9u, &req) < 0)
        fprintf(stderr, "mi8-net: passive scan deferred errno=%d\n", errno);
    else
        fprintf(stderr, "mi8-net: passive scan queued\n");
    close(fd);
}
@interface M8NoRedirect:NSObject <NSURLSessionTaskDelegate>
@end
@implementation M8NoRedirect
-(void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task willPerformHTTPRedirection:(NSHTTPURLResponse *)response newRequest:(NSURLRequest *)request completionHandler:(void (^)(NSURLRequest *))handler {
    (void)session;(void)task;(void)response;(void)request;handler(nil);
}
@end
static BOOL number(id v) {
    return [v isKindOfClass:NSNumber.class] && CFGetTypeID((__bridge CFTypeRef)v)!=CFBooleanGetTypeID() && isfinite([v doubleValue]);
}
static CLLocation *decodeNetwork(NSData *data, BOOL ipOnly) {
    if(!data.length || data.length>16384)return nil;
    id json=[NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
    if(![json isKindOfClass:NSDictionary.class] || ![json[@"location"] isKindOfClass:NSDictionary.class])return nil;
    id lat=json[@"location"][@"lat"],lon=json[@"location"][@"lng"],acc=json[@"accuracy"];
    if(!number(lat)||!number(lon)||!number(acc))return nil;
    CLLocationCoordinate2D c=CLLocationCoordinate2DMake([lat doubleValue],[lon doubleValue]);
    double r=[acc doubleValue];
    if(!CLLocationCoordinate2DIsValid(c)||(!c.latitude&&!c.longitude)||r<=0||r>500000)return nil;
    BOOL ip=ipOnly || [json[@"fallback"] isEqual:@"ipf"];
    r=MAX(r,ip?50000.:250.);
    fprintf(stderr,"mi8-net: estimate fallback=%d accuracy=%.0fm\n",ip,r);
    return [[CLLocation alloc] initWithCoordinate:c altitude:0 horizontalAccuracy:r verticalAccuracy:-1 timestamp:[NSDate date]];
}
static int networkLoop(void) {
    struct sockaddr_un address = liveAddress();
    int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd < 0) return 1;
    struct stat st;
    if (!lstat(address.sun_path, &st) &&
        (!S_ISSOCK(st.st_mode) || st.st_uid != 0 || unlink(address.sun_path))) {
        close(fd);
        return 1;
    }
    mode_t old = umask(077);
    int bound = bind(fd, (struct sockaddr *)&address, sizeof(address));
    umask(old);
    if (bound) {
        perror("mi8-net: bind");
        close(fd);
        return 1;
    }
    signal(SIGINT, stop_feed);
    signal(SIGTERM, stop_feed);
    id<Mi8LocationProvider> provider = [[NSClassFromString(@"CLSimulationManager") alloc] init];
    for (NSString *name in @[@"clearSimulatedLocations", @"appendSimulatedLocation:",
                             @"startLocationSimulation", @"stopLocationSimulation"]) {
        if (![(id)provider respondsToSelector:NSSelectorFromString(name)]) {
            close(fd);
            unlink(address.sun_path);
            return 2;
        }
    }
    NSURLSessionConfiguration *config = NSURLSessionConfiguration.ephemeralSessionConfiguration;
    config.HTTPCookieStorage = nil;
    config.URLCache = nil;
    config.URLCredentialStorage = nil;
    config.timeoutIntervalForResource = 15;
    NSURLSession *session = [NSURLSession sessionWithConfiguration:config
        delegate:[M8NoRedirect new] delegateQueue:NSOperationQueue.mainQueue];
    __block NSURLSessionDataTask *task = nil;
    __block CLLocation *wifiFix = nil;
    __block double wifiStamp = -1;
    CLLocation *gpsFix = nil;
    double gpsStamp = -1, nextRequest = 0, checkRoute = 0, publishedStamp = -1;
    enum mi8_location_source publishedSource = MI8_LOCATION_NONE;
    BOOL wifi = NO, wasEnabled = NO;
    fprintf(stderr, "mi8-net: shared provider ready\n");

    while (!stopping) @autoreleasepool {
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.25]];
        double now = NSProcessInfo.processInfo.systemUptime;
        BOOL enabled = [CLLocationManager locationServicesEnabled];

        if (!enabled) {
            [task cancel];
            task = nil;
            wifiFix = nil;
            gpsFix = nil;
            gpsStamp = wifiStamp = -1;
            wifi = NO;
            nextRequest = checkRoute = now;
        } else if (!wasEnabled || now >= checkRoute) {
            BOOL connected = wifiConnected();
            checkRoute = now + 2;
            if (wifi != connected || !wasEnabled) {
                wifi = connected;
                [task cancel];
                task = nil;
                wifiFix = nil;
                wifiStamp = -1;
                nextRequest = now;
            }
        }
        wasEnabled = enabled;

        /* Drain even while permission is off so an old fix cannot reappear
         * when the service is enabled again. */
        unsigned char packet[sizeof(struct mi8_live) + 1];
        ssize_t length;
        while ((length = recv(fd, packet, sizeof(packet), MSG_DONTWAIT)) >= 0) {
            if (length != (ssize_t)sizeof(struct mi8_live) || !enabled) continue;
            struct mi8_live v;
            memcpy(&v, packet, sizeof(v));
            now = NSProcessInfo.processInfo.systemUptime;
            if (v.uptime <= gpsStamp || !mi8_location_fresh(now, v.uptime, 5) ||
                !isfinite(v.accuracy) || v.accuracy <= 0 || v.accuracy > 1000 ||
                !isfinite(v.lat) || !isfinite(v.lon)) continue;
            CLLocationCoordinate2D point = CLLocationCoordinate2DMake(v.lat, v.lon);
            if (!CLLocationCoordinate2DIsValid(point)) continue;
            gpsStamp = v.uptime;
            gpsFix = [[CLLocation alloc] initWithCoordinate:point altitude:0
                horizontalAccuracy:v.accuracy verticalAccuracy:-1
                timestamp:[NSDate dateWithTimeIntervalSinceNow:v.uptime - now]];
        }

        now = NSProcessInfo.processInfo.systemUptime;
        enum mi8_location_source source = mi8_location_source_for(
            enabled, wifi, now, gpsStamp, wifiStamp);
        if (source == MI8_LOCATION_GNSS) {
            /* GPS has priority. A previous Wi-Fi result remains usable until
             * its own timestamp expires, even if a query is cancelled. */
            if (task) {
                [task cancel];
                task = nil;
            }
            nextRequest = now;
        } else if (enabled && wifi && now >= nextRequest && !task) {
            NSArray *aps = wifiSignals();
            BOOL ipOnly = aps.count < 2;
            if (ipOnly) requestWifiScan();
            NSDictionary *body = @{@"wifiAccessPoints":ipOnly ? @[] : aps,
                                   @"fallbacks":@{@"ipf":@YES, @"lacf":@NO}};
            NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:
                [NSURL URLWithString:@"https://api.beacondb.net/v1/geolocate"]];
            request.HTTPMethod = @"POST";
            request.HTTPBody = [NSJSONSerialization dataWithJSONObject:body options:0 error:NULL];
            [request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
            [request setValue:@"Mi8-Dipper-CoreLocation/1.0" forHTTPHeaderField:@"User-Agent"];
            // Retry soon for real AP observations, but avoid an immediate retry loop.
            nextRequest = now + (ipOnly ? 20 : 90);
            fprintf(stderr, "mi8-net: Wi-Fi query APs=%lu\n", (unsigned long)aps.count);
            __block __weak NSURLSessionDataTask *owner = nil;
            task = [session dataTaskWithRequest:request completionHandler:
                ^(NSData *data, NSURLResponse *response, NSError *error) {
                    if (!task || task != owner) return;
                    task = nil;
                    NSInteger status = [response isKindOfClass:NSHTTPURLResponse.class] ?
                        [(NSHTTPURLResponse *)response statusCode] : 0;
                    fprintf(stderr, "mi8-net: http=%ld error=%ld\n", (long)status, (long)error.code);
                    if (error || status != 200 || ![CLLocationManager locationServicesEnabled] ||
                        !wifiConnected()) return;
                    CLLocation *result = decodeNetwork(data, ipOnly);
                    if (result) {
                        wifiFix = result;
                        wifiStamp = NSProcessInfo.processInfo.systemUptime;
                    }
                }];
            owner = task;
            [task resume];
        }

        CLLocation *position = source == MI8_LOCATION_GNSS ? gpsFix :
            source == MI8_LOCATION_WIFI ? wifiFix : nil;
        double stamp = source == MI8_LOCATION_GNSS ? gpsStamp :
            source == MI8_LOCATION_WIFI ? wifiStamp : -1;
        if (source == publishedSource && stamp == publishedStamp) continue;
        if (publishedSource != source) {
            [provider stopLocationSimulation];
            [provider clearSimulatedLocations];
        }
        if (position) {
            if (publishedSource == source) [provider clearSimulatedLocations];
            if ([(id)provider respondsToSelector:@selector(setLocationRepeatBehavior:)])
                [provider setLocationRepeatBehavior:2];
            [provider appendSimulatedLocation:position];
            if ([(id)provider respondsToSelector:@selector(flush)]) [provider flush];
            [provider startLocationSimulation];
        }
        if (publishedSource != source)
            fprintf(stderr, "mi8-net: CoreLocation source=%s\n",
                    source == MI8_LOCATION_GNSS ? "gnss" : source == MI8_LOCATION_WIFI ? "wifi" : "none");
        publishedSource = source;
        publishedStamp = stamp;
    }
    [session invalidateAndCancel];
    [provider stopLocationSimulation];
    [provider clearSimulatedLocations];
    close(fd);
    unlink(address.sun_path);
    return 0;
}
