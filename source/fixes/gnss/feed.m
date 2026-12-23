#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "nmea.h"

@interface CLLocationManager (Mi8LocationServices)
+ (void)setLocationServicesEnabled:(BOOL)enabled;
@end

@protocol Mi8LocationProvider
- (void)flush;
- (void)setLocationRepeatBehavior:(unsigned char)value;
- (void)clearSimulatedLocations;
- (void)appendSimulatedLocation:(CLLocation *)location;
- (void)startLocationSimulation;
- (void)stopLocationSimulation;
@end

static volatile sig_atomic_t stopping;
static void stop_feed(int signo) { (void)signo; stopping = 1; }

#include "network-location.inc"

/* The producer supplies decoded live NMEA, never raw BCM SSI frames. */
int main(int argc, const char *argv[])
{
    if (argc == 2 && !strcmp(argv[1], "--network")) { @autoreleasepool { return networkLoop(); } }
    if (argc == 2 && !strcmp(argv[1], "--location-job")) {
        sleep(50);
        @autoreleasepool {
            fprintf(stderr, "mi8-location: uid=%d before=%d\n", getuid(), (int)[CLLocationManager locationServicesEnabled]);
            if (![CLLocationManager respondsToSelector:@selector(setLocationServicesEnabled:)]) return 2;
            if (![CLLocationManager locationServicesEnabled])
                [CLLocationManager setLocationServicesEnabled:YES];
            for (unsigned i=0; i<3; ++i) {
                [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:4]];
                fprintf(stderr, "mi8-location: recheck=%u services=%d\n", i+1, (int)[CLLocationManager locationServicesEnabled]);
            }
            return [CLLocationManager locationServicesEnabled] ? 0 : 1;
        }
    }
    if (argc == 2 && !strcmp(argv[1], "--mobile-enable")) {
        if (setgid(501) || setuid(501)) { perror("mi8-gnss: mobile identity"); return 1; }
        @autoreleasepool {
            if (![CLLocationManager respondsToSelector:@selector(setLocationServicesEnabled:)]) return 2;
            if (![CLLocationManager locationServicesEnabled])
                [CLLocationManager setLocationServicesEnabled:YES];
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:3]];
            fprintf(stderr, "mi8-gnss: mobile services=%d\n", (int)[CLLocationManager locationServicesEnabled]);
        }
        return 0;
    }
    @autoreleasepool {
        BOOL fifo = argc == 3 && !strcmp(argv[1], "--fifo");
        if (argc != 1 && !fifo) return 2;
        const char *inputPath = fifo ? argv[2] : "/dev/mi8-gnss-nmea";
        int fd = open(inputPath, O_RDONLY | O_NONBLOCK | O_NOFOLLOW);
        if (fd < 0) { perror("mi8-gnss: live input"); return 1; }
        struct stat st;
        if (fstat(fd, &st) || (fifo ? !S_ISFIFO(st.st_mode) : !S_ISCHR(st.st_mode))) {
            close(fd); return 1;
        }
        const char *networkSetting = getenv("MI8_NETWORK_LOCATION");
        BOOL networkProvider = networkSetting && !strcmp(networkSetting, "1");
        id<Mi8LocationProvider> provider = networkProvider ? nil : [[NSClassFromString(@"CLSimulationManager") alloc] init];
        for (NSString *name in @[@"clearSimulatedLocations", @"appendSimulatedLocation:",
                                 @"startLocationSimulation", @"stopLocationSimulation"]) {
            if (!networkProvider && ![(id)provider respondsToSelector:NSSelectorFromString(name)]) {
                fprintf(stderr, "mi8-gnss: missing CoreLocation selector %s\n", name.UTF8String);
                close(fd);
                return 2;
            }
        }
        signal(SIGTERM, stop_feed);
        signal(SIGINT, stop_feed);
        struct receiver receiver = {0};
        struct pollfd input = {.fd = fd, .events = POLLIN};
        char buffer[512], line[256];
        unsigned validNmea = 0, epochs = 0, gsv = 0, rmc = 0;
        int bestSignal = 0;
        size_t used = 0;
        if (getenv("MI8_GNSS_ENABLE_LOCATION") &&
            ![CLLocationManager locationServicesEnabled]) {
            if ([CLLocationManager respondsToSelector:@selector(setLocationServicesEnabled:)]) {
                [CLLocationManager setLocationServicesEnabled:YES];
                for (unsigned i = 0; i < 30 && !stopping; ++i) {
                    if ([CLLocationManager locationServicesEnabled]) break;
                    usleep(100000);
                }
            } else {
                fprintf(stderr, "mi8-gnss: location services setter unavailable\n");
            }
            fprintf(stderr, "mi8-gnss: enable request services=%d\n",
                    (int)[CLLocationManager locationServicesEnabled]);
        }
        fprintf(stderr, "mi8-gnss: provider ready services=%d\n", (int)[CLLocationManager locationServicesEnabled]);
        BOOL loggedFix = NO;
        BOOL active = NO;
        BOOL receivedData = NO;
        double last = 0, lastByte = 0;
        BOOL stalled = NO;
        double opened = NSProcessInfo.processInfo.systemUptime;
        while (!stopping) {
            @autoreleasepool {
                [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
                int ready = poll(&input, 1, 250);
                if (ready < 0 && errno == EINTR) continue;
                double now = NSProcessInfo.processInfo.systemUptime;
                if (ready < 0 || (input.revents & (POLLERR | POLLNVAL))) break;
                /* A FIFO reader may open just before glgps attaches its writer. */
                if ((input.revents & POLLHUP) && !(input.revents & POLLIN)) {
                    if (fifo && !receivedData && now - opened < 20) {
                        usleep(100000);
                        continue;
                    }
                    break;
                }
                if (active && (now-last > 5 || ![CLLocationManager locationServicesEnabled])) {
                    [provider stopLocationSimulation];
                    [provider clearSimulatedLocations];
                    active = NO;
                }
                if (!ready) {
                    if (fifo && receivedData && now-lastByte >= 30) {
                        fprintf(stderr,"mi8-gnss: FIFO idle 30s valid=%u epochs=%u\n",validNmea,epochs);
                        stalled = YES;
                        break;
                    }
                    continue;
                }
                ssize_t length = read(fd, buffer, sizeof(buffer));
                if (length < 0 && (errno == EAGAIN || errno == EINTR)) continue;
                if (length <= 0) break;
                if (!receivedData) fprintf(stderr, "mi8-gnss: input active\n");
                lastByte = now;
                receivedData = YES;
                for (ssize_t i = 0; i < length; i++) {
                    if (buffer[i] == '$') used = 0;
                    if (buffer[i] != '\n') {
                        if (used < sizeof(line)) line[used++] = buffer[i];
                        continue;
                    }
                    size_t n = used;
                    used = 0;
                    if (n >= sizeof(line) || memchr(line, 0, n)) continue;
                    line[n] = 0;
                    line[strcspn(line, "\r\n")] = 0;
                    char *star = strchr(line, '*');
                    if (line[0]=='$' && line[1]=='G' && star && star-line>6 && line[6]==',' &&
                        strlen(star+1)==2 && strspn(star+1,"0123456789abcdefABCDEF")==2 &&
                        strspn(line+1,"ABCDEFGHIJKLMNOPQRSTUVWXYZ")==5) {
                        unsigned sum=0;
                        for (char *q=line+1;q<star;q++) sum^=(unsigned char)*q;
                        if (sum==strtoul(star+1,NULL,16)) {
                            ++validNmea;
                            char copy[256], *f[24], *cur=copy;
                            memcpy(copy,line,(size_t)(star-line));
                            copy[star-line]=0;
                            size_t nf=0;
                            while (cur && nf<24) f[nf++]=strsep(&cur,",");
                            if (!strcmp(copy+3,"GSV") && nf>=4) {
                                for (size_t k=7;k<nf;k+=4) {
                                    int v=atoi(f[k]);
                                    if (v>bestSignal && v<=99) bestSignal=v;
                                }
                                if (++gsv<=6 || gsv%30==0)
                                    fprintf(stderr,"mi8-sky: %.5s visible=%d peak=%d\n",copy+1,atoi(f[3]),bestSignal);
                            } else if (!strcmp(copy+3,"RMC") && nf>=3) {
                                rmc=!strcmp(f[2],"A");
                            } else if (!strcmp(copy+3,"GGA") && nf>=9) {
                                if (++epochs<=3 || epochs%10==0) {
                                    fprintf(stderr,"mi8-sky: epoch=%u quality=%d used=%d coords=%d priorRMC=%u gsv=%u peak=%d services=%d\n",
                                        epochs,atoi(f[6]),atoi(f[7]),*f[2] && *f[4],rmc,gsv,bestSignal,(int)[CLLocationManager locationServicesEnabled]);
                                    bestSignal=0;
                                }
                            }
                            if (validNmea<=8 || validNmea%100==0)
                                fprintf(stderr,"mi8-gnss: NMEA valid=%u type=%.5s\n",validNmea,line+1);
                        }
                    }
                    struct observation fix;
                    if (!mi8_fix(&receiver, line, &fix)) continue;
                    BOOL enabled = [CLLocationManager locationServicesEnabled];
                    if (!loggedFix) fprintf(stderr, "mi8-gnss: matched fix services=%d\n", (int)enabled);
                    loggedFix = YES;
                    if (!enabled) continue;
                    if (networkProvider) {
                        if (!sendLive(fix, now))
                            fprintf(stderr, "mi8-gnss: shared position provider temporarily unavailable\n");
                        continue;
                    }
                    CLLocationCoordinate2D point = CLLocationCoordinate2DMake(fix.latitude, fix.longitude);
                    // HDOP is dimensionless. Assume 10 m UERE until the producer supplies accuracy.
                    CLLocation *position = [[CLLocation alloc] initWithCoordinate:point altitude:0
                        horizontalAccuracy:MAX(10.0, fix.hdop * 10) verticalAccuracy:-1
                        timestamp:[NSDate date]];
                    if (!active) [provider stopLocationSimulation];
                    [provider clearSimulatedLocations];
                    if ([(id)provider respondsToSelector:@selector(setLocationRepeatBehavior:)])
                        [provider setLocationRepeatBehavior:2];
                    [provider appendSimulatedLocation:position];
                    if ([(id)provider respondsToSelector:@selector(flush)]) [provider flush];
                    [provider startLocationSimulation];
                    if (!active) {
                        fprintf(stderr, "mi8-gnss: CoreLocation simulation requested\n");
                    }
                    active = YES;
                    last = now;
                }
            }
        }
        if (active) {
            [provider stopLocationSimulation];
            [provider clearSimulatedLocations];
        }
        close(fd);
        if (stalled && !stopping) return 75;
    }
    return 0;
}

