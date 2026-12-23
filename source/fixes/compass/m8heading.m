#import <CoreLocation/CoreLocation.h>
#import <CoreMotion/CoreMotion.h>
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>
#include "heading-filter.h"
#include "magnetic-declination.h"

typedef struct {
    CMMagneticField field;
    CMAcceleration gravity;
    NSTimeInterval time;
    double angle;
} M8Sample;

static CMMotionManager *feed;
static char locationKey, motionKey;
static M8HeadingFilter headingFilter;

static void headingLog(const char *format, ...) {
    char line[256];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (length <= 0) return;
    int fd = open("/dev/console", O_WRONLY | O_NOCTTY | O_CLOEXEC);
    if (fd < 0) fd = STDERR_FILENO;
    (void)write(fd, line, (size_t)(length < (int)sizeof(line) ? length : (int)sizeof(line)-1));
    if (fd != STDERR_FILENO) close(fd);
}

static BOOL rejectSample(const char *reason, double value) {
    static double last = -10;
    double now = NSProcessInfo.processInfo.systemUptime;
    @synchronized (CMMotionManager.class) {
        if (now - last >= 5) {
            last = now;
            headingLog("M8HEADING unavailable reason=%s value=%.3f\n", reason, value);
        }
    }
    return NO;
}

@interface M8PositionSource : NSObject <CLLocationManagerDelegate>
@property(nonatomic,strong) CLLocationManager *manager;
@property(nonatomic) double declination;
@property(nonatomic) double validUntil;
- (void)start;
- (void)stop;
@end

@implementation M8PositionSource
- (void)start {
    if (!self.manager) {
        self.manager = [CLLocationManager new];
        self.manager.delegate = self;
        self.manager.desiredAccuracy = kCLLocationAccuracyKilometer;
    }
    CLAuthorizationStatus auth = self.manager.authorizationStatus;
    if ([CLLocationManager locationServicesEnabled] &&
        (auth == kCLAuthorizationStatusAuthorizedAlways ||
         auth == kCLAuthorizationStatusAuthorizedWhenInUse) &&
        UIApplication.sharedApplication.applicationState == UIApplicationStateActive)
        [self.manager startUpdatingLocation];
    else
        [self stop];
}
- (void)stop {
    [self.manager stopUpdatingLocation];
    self.validUntil = 0;
}
- (void)locationManagerDidChangeAuthorization:(CLLocationManager *)manager {
    (void)manager;
    [self start];
}
- (void)locationManager:(CLLocationManager *)manager didUpdateLocations:(NSArray<CLLocation *> *)locations {
    CLLocation *location = locations.lastObject;
    CLAuthorizationStatus auth = manager.authorizationStatus;
    if (!location || ![CLLocationManager locationServicesEnabled] ||
        (auth != kCLAuthorizationStatusAuthorizedAlways && auth != kCLAuthorizationStatusAuthorizedWhenInUse) ||
        location.horizontalAccuracy < 0 || location.horizontalAccuracy > 100000 ||
        fabs(location.timestamp.timeIntervalSinceNow) > 120 ||
        !CLLocationCoordinate2DIsValid(location.coordinate)) return;
    NSCalendar *calendar = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    calendar.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    NSInteger year = [calendar component:NSCalendarUnitYear fromDate:location.timestamp];
    NSUInteger day = [calendar ordinalityOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitYear forDate:location.timestamp];
    NSUInteger days = [calendar rangeOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitYear forDate:location.timestamp].length;
    double decimalYear = year + (day - 1.0)/days;
    double value;
    double height = location.verticalAccuracy >= 0 ? location.altitude/1000.0 : 0;
    if (!m8_magnetic_declination(location.coordinate.latitude, location.coordinate.longitude,
             height, decimalYear, &value)) {
        self.validUntil = 0;
        return;
    }
    self.declination = value;
    self.validUntil = NSProcessInfo.processInfo.systemUptime + 120;
    headingLog("M8HEADING magnetic model available; declination=%.2f\n", value);
}
@end

static M8PositionSource *positionSource;

static void startPositionSource(void) {
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!positionSource) positionSource = [M8PositionSource new];
        [positionSource start];
    });
}

static double trueHeadingFor(double magnetic) {
    if (!positionSource || ![CLLocationManager locationServicesEnabled] ||
        NSProcessInfo.processInfo.systemUptime >= positionSource.validUntil) return -1;
    return fmod(magnetic + positionSource.declination + 360, 360);
}

static BOOL sampleHeading(M8Sample *result) {
    CMAccelerometerData *a = feed.accelerometerData;
    CMMagnetometerData *m = feed.magnetometerData;
    if (!a || !m) return rejectSample("missing-motion", (a ? 1 : 0) | (m ? 2 : 0));
    const double now = NSProcessInfo.processInfo.systemUptime;
    if (fabs(now-a.timestamp) > 0.25 || fabs(now-m.timestamp) > 0.25 ||
        fabs(a.timestamp-m.timestamp) > 0.25)
        return rejectSample("sample-age", MAX(fabs(now-a.timestamp), fabs(now-m.timestamp)));
    CMAcceleration g = a.acceleration;
    const double length = hypot(hypot(g.x,g.y),g.z);
    if (!(length >= 0.85 && length <= 1.15)) return rejectSample("acceleration", length);
    g = (CMAcceleration){g.x/length, g.y/length, g.z/length};
    if (hypot(g.x,g.z) < 0.2) return rejectSample("orientation", hypot(g.x,g.z));

    /* This dipper only. A full rotation on 2026-12-21 gave a hard-iron
     * center of (-65.58, 37.39, -216.25) uT, radius 67.90 uT, 605/617
     * samples within 4 uT. Keep a bounded disturbance check and report
     * low confidence until an independent north reference is available. */
    const CMMagneticField raw = m.magneticField;
    if (!isfinite(raw.x) || !isfinite(raw.y) || !isfinite(raw.z) ||
        fabs(raw.x) > 4912 || fabs(raw.y) > 4912 || fabs(raw.z) > 4912)
        return rejectSample("invalid-magnetic-field", 0);
    const CMMagneticField b = {raw.x + 65.58, raw.y - 37.39, raw.z + 216.25};
    const double field = hypot(hypot(b.x,b.y),b.z);
    if (fabs(field - 67.90) > 15.0) return rejectSample("magnetic-field", field);
    const double eastX = g.y*b.z - g.z*b.y;
    const double eastY = g.z*b.x - g.x*b.z;
    const double eastZ = g.x*b.y - g.y*b.x;
    if (hypot(hypot(eastX,eastY),eastZ) < 5)
        return rejectSample("horizontal-field", hypot(hypot(eastX,eastY),eastZ));
    const double northY = b.y - g.y*(g.x*b.x + g.y*b.y + g.z*b.z);
    const double angle = fmod(atan2(eastY,northY)*(180/M_PI)+360,360);
    double filtered;
    @synchronized (CMMotionManager.class) {
        filtered = m8_filter_heading(&headingFilter, angle, m.timestamp);
    }
    *result = (M8Sample){b,g,m.timestamp,filtered};
    return YES;
}

static void startFeed(void) {
    @synchronized (CMMotionManager.class) {
        if (!feed) {
            feed = [CMMotionManager new];
            feed.accelerometerUpdateInterval = 0.05;
            feed.magnetometerUpdateInterval = 0.05;
        }
        if (!feed.accelerometerActive) [feed startAccelerometerUpdates];
        if (!feed.magnetometerActive) [feed startMagnetometerUpdates];
    }
    startPositionSource();
}

static void stopFeed(void) {
    @synchronized (CMMotionManager.class) {
        [feed stopAccelerometerUpdates];
        [feed stopMagnetometerUpdates];
        headingFilter = (M8HeadingFilter){0};
    }
    [positionSource stop];
}

static void note(M8Sample sample, const char *path) {
    static double last;
    @synchronized (CMMotionManager.class) {
        if (sample.time-last < 1) return;
        last = sample.time;
        headingLog("M8HEADING %s %.2f deg %.2f %.2f %.2f uT t=%.3f\n",
                path,sample.angle,sample.field.x,sample.field.y,sample.field.z,sample.time);
    }
}

@interface M8Heading : CLHeading
@property M8Sample sample;
@property (strong) NSDate *date;
@end
@implementation M8Heading
- (double)magneticHeading { return self.sample.angle; }
- (double)trueHeading { return trueHeadingFor(self.sample.angle); }
- (double)headingAccuracy { return 45; } // Conservative estimate for the prototype.
- (double)x { return self.sample.field.x; }
- (double)y { return self.sample.field.y; }
- (double)z { return self.sample.field.z; }
- (NSDate *)timestamp { return self.date; }
@end

@interface M8Motion : CMDeviceMotion
@property M8Sample sample;
@property BOOL trueNorth;
@end
@implementation M8Motion
- (double)heading {
    double corrected = self.trueNorth ? trueHeadingFor(self.sample.angle) : -1;
    return corrected >= 0 ? corrected : self.sample.angle;
}
- (double)headingAccuracy { return 45; }
- (double)timestamp { return self.sample.time; }
- (CMAcceleration)gravity { return self.sample.gravity; }
- (BOOL)isInitialized { return YES; }
- (int)magneticFieldCalibrationLevel {
    // Stock Compass 16.5 uses this private level as a nonzero validity
    // predicate. The public magnetic-field accuracy remains Low (0).
    // M8Motion exists only after sampleHeading has accepted the sample.
    return 1;
}
- (CMCalibratedMagneticField)magneticField {
    return (CMCalibratedMagneticField){self.sample.field,CMMagneticFieldCalibrationAccuracyLow};
}
@end

@interface M8Subscription : NSObject
@property (weak) CLLocationManager *manager;
@property (strong) M8Heading *last;
@property (strong) dispatch_source_t timer;
- (void)start;
@end
@implementation M8Subscription
- (void)start {
    __weak M8Subscription *weakSelf = self;
    self.timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,0,0,dispatch_get_main_queue());
    dispatch_source_set_timer(self.timer,DISPATCH_TIME_NOW,NSEC_PER_SEC/20,NSEC_PER_MSEC*5);
    dispatch_source_set_event_handler(self.timer,^{
        M8Subscription *sub = weakSelf;
        CLLocationManager *manager = sub.manager;
        if (!manager || UIApplication.sharedApplication.applicationState != UIApplicationStateActive) return;
        CLAuthorizationStatus auth = manager.authorizationStatus;
        if (auth == kCLAuthorizationStatusDenied || auth == kCLAuthorizationStatusRestricted) return;
        M8Sample s;
        if (!sampleHeading(&s) || (sub.last && s.time <= sub.last.sample.time)) return;
        switch (manager.headingOrientation) {
            case CLDeviceOrientationPortraitUpsideDown: s.angle += 180; break;
            case CLDeviceOrientationLandscapeLeft: s.angle += 90; break;
            case CLDeviceOrientationLandscapeRight: s.angle -= 90; break;
            default: break;
        }
        s.angle = fmod(s.angle+360,360);
        if (sub.last && manager.headingFilter > 0 &&
            fabs(remainder(s.angle-sub.last.sample.angle,360)) < manager.headingFilter) return;
        M8Heading *value = [M8Heading new];
        value.sample = s;
        value.date = [NSDate dateWithTimeIntervalSinceNow:s.time-NSProcessInfo.processInfo.systemUptime];
        sub.last = value;
        id<CLLocationManagerDelegate> delegate = manager.delegate;
        if ([delegate respondsToSelector:@selector(locationManager:didUpdateHeading:)]) {
            [delegate locationManager:manager didUpdateHeading:value];
            note(s,"CL");
        }
    });
    dispatch_resume(self.timer);
}
- (void)dealloc { if (_timer) dispatch_source_cancel(_timer); }
@end

static void (*origStartHeading)(id,SEL), (*origStopHeading)(id,SEL);
static id (*origHeading)(id,SEL), (*origMotion)(id,SEL);
static void (*origStartMotion)(id,SEL,CMAttitudeReferenceFrame), (*origStopMotion)(id,SEL);

static void startHeading(id manager, SEL cmd) {
    if (objc_getAssociatedObject(manager,&locationKey)) return;
    startFeed();
    if (!feed.accelerometerAvailable || !feed.magnetometerAvailable) {
        origStartHeading(manager,cmd);
        return;
    }
    M8Subscription *sub = [M8Subscription new];
    sub.manager = manager;
    objc_setAssociatedObject(manager,&locationKey,sub,OBJC_ASSOCIATION_RETAIN);
    [sub start];
}
static void stopHeading(id manager, SEL cmd) {
    if (objc_getAssociatedObject(manager,&locationKey))
        objc_setAssociatedObject(manager,&locationKey,nil,OBJC_ASSOCIATION_RETAIN);
    else origStopHeading(manager,cmd);
}
static id getHeading(id manager, SEL cmd) {
    M8Subscription *sub = objc_getAssociatedObject(manager,&locationKey);
    return sub ? sub.last : origHeading(manager,cmd);
}
static void startMotion(id manager, SEL cmd, CMAttitudeReferenceFrame frame) {
    startFeed();
    if (feed.accelerometerAvailable && feed.magnetometerAvailable)
        objc_setAssociatedObject(manager,&motionKey,@(frame),OBJC_ASSOCIATION_RETAIN);
    else origStartMotion(manager,cmd,frame);
}
static void stopMotion(id manager, SEL cmd) {
    if (objc_getAssociatedObject(manager,&motionKey))
        objc_setAssociatedObject(manager,&motionKey,nil,OBJC_ASSOCIATION_RETAIN);
    else origStopMotion(manager,cmd);
}
static id getMotion(id manager, SEL cmd) {
    NSNumber *frame = objc_getAssociatedObject(manager,&motionKey);
    if (!frame) return origMotion(manager,cmd);
    M8Sample s;
    if (!sampleHeading(&s)) return nil;
    M8Motion *value = [M8Motion new];
    value.sample = s;
    value.trueNorth = frame.unsignedIntegerValue == CMAttitudeReferenceFrameXTrueNorthZVertical;
    note(s,"CM");
    return value;
}
static IMP hook(Class cls, SEL name, IMP imp) {
    Method m = class_getInstanceMethod(cls,name);
    return m ? method_setImplementation(m,imp) : NULL;
}

__attribute__((constructor)) static void install(void) {
    @autoreleasepool {
        if (!getprogname() || strcmp(getprogname(),"Compass")) return;
        NSString *identity = NSBundle.mainBundle.bundleIdentifier.lowercaseString;
        if (![identity isEqualToString:@"com.apple.compass"]) {
            // The main bundle identifier may be unavailable while dyld is
            // running constructors. Confirm the stock executable instead.
            char executable[1024];
            uint32_t size = sizeof(executable);
            if (_NSGetExecutablePath(executable, &size) ||
                strcmp(executable, "/Applications/Compass.app/Compass")) {
                headingLog("M8HEADING adapter skipped: Compass identity unavailable\n");
                return;
            }
        }
        Class loc = CLLocationManager.class, cm = CMMotionManager.class;
        origStartHeading = (void *)hook(loc,@selector(startUpdatingHeading),(IMP)startHeading);
        origStopHeading = (void *)hook(loc,@selector(stopUpdatingHeading),(IMP)stopHeading);
        origHeading = (void *)hook(loc,@selector(heading),(IMP)getHeading);
        origStartMotion = (void *)hook(cm,@selector(startDeviceMotionUpdatesUsingReferenceFrame:),(IMP)startMotion);
        origStopMotion = (void *)hook(cm,@selector(stopDeviceMotionUpdates),(IMP)stopMotion);
        origMotion = (void *)hook(cm,@selector(deviceMotion),(IMP)getMotion);
        headingLog("M8HEADING adapter installed; motion=%d heading=%d\n",
                origStartMotion && origMotion, origStartHeading && origHeading);
        NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
        [center addObserverForName:UIApplicationWillResignActiveNotification object:nil
                             queue:NSOperationQueue.mainQueue usingBlock:^(__unused NSNotification *n) { stopFeed(); }];
        [center addObserverForName:UIApplicationDidBecomeActiveNotification object:nil
                             queue:NSOperationQueue.mainQueue usingBlock:^(__unused NSNotification *n) {
            if (feed) startFeed();
        }];
    }
}
