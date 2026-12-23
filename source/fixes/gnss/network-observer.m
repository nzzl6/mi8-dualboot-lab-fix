#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <math.h>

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
@interface Mi8NetworkObserver : NSObject <CLLocationManagerDelegate>
@property(nonatomic,strong) CLLocationManager *manager;
@end
@implementation Mi8NetworkObserver
- (void)locationManagerDidChangeAuthorization:(CLLocationManager *)m {
    report("mi8-network-observer: authorization=%d precise=%d\n",
           (int)m.authorizationStatus, m.accuracyAuthorization == CLAccuracyAuthorizationFullAccuracy);
    if(m.authorizationStatus==kCLAuthorizationStatusAuthorizedAlways ||
       m.authorizationStatus==kCLAuthorizationStatusAuthorizedWhenInUse)
        [m startUpdatingLocation];
}
- (void)locationManager:(CLLocationManager *)m didFailWithError:(NSError *)e {
    report("mi8-network-observer: error=%ld\n",(long)e.code);
}
- (void)locationManager:(CLLocationManager *)m didUpdateLocations:(NSArray<CLLocation *> *)locations {
    CLLocation *l=locations.lastObject;
    if (!l) return;
    report("mi8-network-observer: callback age=%.1f accuracy=%.0f precise=%d simulated=%d\n",
           -l.timestamp.timeIntervalSinceNow,l.horizontalAccuracy,
           m.accuracyAuthorization == CLAccuracyAuthorizationFullAccuracy,
           l.sourceInformation.isSimulatedBySoftware);
}
@end
static Mi8NetworkObserver *observer;
__attribute__((constructor)) static void installObserver(void){
    if(strcmp(getprogname(),"Compass"))return;
    dispatch_async(dispatch_get_main_queue(),^{
        report("mi8-network-observer: Compass test client started\n");
        observer=[Mi8NetworkObserver new];
        observer.manager=[CLLocationManager new];
        observer.manager.delegate=observer;
        observer.manager.desiredAccuracy=kCLLocationAccuracyBest;
        [observer locationManagerDidChangeAuthorization:observer.manager];
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,240*NSEC_PER_SEC),dispatch_get_main_queue(),^{[observer.manager stopUpdatingLocation];observer=nil;});
    });
}
