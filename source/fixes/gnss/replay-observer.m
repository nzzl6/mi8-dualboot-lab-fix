#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <math.h>
#include "nmea.h"
#include <fcntl.h>
#include <stdarg.h>
static void report(const char *format,...)
{
 char line[384];va_list ap;va_start(ap,format);
 int n=vsnprintf(line,sizeof(line),format,ap);va_end(ap);
 if(n<=0)return;
 int fd=open("/dev/console",O_WRONLY|O_NOCTTY|O_CLOEXEC);
 if(fd<0)fd=STDERR_FILENO;
 (void)write(fd,line,(size_t)(n<(int)sizeof(line)?n:(int)sizeof(line)-1));
 if(fd!=STDERR_FILENO)close(fd);
}
@interface Mi8ReplayObserver : NSObject <CLLocationManagerDelegate>
@property(nonatomic,strong) CLLocationManager *manager;
@end
@implementation Mi8ReplayObserver
- (void)locationManagerDidChangeAuthorization:(CLLocationManager *)m {
    report("mi8-observer: authorization=%d\n",(int)m.authorizationStatus);
    if(m.authorizationStatus==kCLAuthorizationStatusAuthorizedAlways ||
       m.authorizationStatus==kCLAuthorizationStatusAuthorizedWhenInUse)
        [m startUpdatingLocation];
}
- (void)locationManager:(CLLocationManager *)m didFailWithError:(NSError *)e {
    report("mi8-observer: error=%ld\n",(long)e.code);
}
- (void)locationManager:(CLLocationManager *)m didUpdateLocations:(NSArray<CLLocation *> *)locations {
    CLLocation *l=locations.lastObject;
    FILE *f=fopen("/redwood/share/replay.nmea","r");
    if(!f||!l){if(f)fclose(f);return;}
    struct receiver r={0};struct observation point;char line[256];int match=0;
    while(fgets(line,sizeof(line),f))if(mi8_fix(&r,line,&point)&&
        fabs(l.coordinate.latitude-point.latitude)<0.000001&&fabs(l.coordinate.longitude-point.longitude)<0.000001)match=1;
    fclose(f);
    BOOL fresh=fabs(l.timestamp.timeIntervalSinceNow)<6;
    report("mi8-observer: didUpdateLocations match=%d fresh=%d simulated=%d\n",match,fresh,l.sourceInformation.isSimulatedBySoftware);
    if(match&&fresh)[m stopUpdatingLocation];
}
@end
static Mi8ReplayObserver *observer;
__attribute__((constructor)) static void installObserver(void){
    if(strcmp(getprogname(),"Compass"))return;
    dispatch_async(dispatch_get_main_queue(),^{
        report("mi8-observer: Compass test client started\n");
        observer=[Mi8ReplayObserver new];
        observer.manager=[CLLocationManager new];
        observer.manager.delegate=observer;
        observer.manager.desiredAccuracy=kCLLocationAccuracyBest;
        [observer locationManagerDidChangeAuthorization:observer.manager];
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,240*NSEC_PER_SEC),dispatch_get_main_queue(),^{[observer.manager stopUpdatingLocation];observer=nil;});
    });
}
