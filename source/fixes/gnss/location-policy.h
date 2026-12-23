#ifndef MI8_LOCATION_POLICY_H
#define MI8_LOCATION_POLICY_H

#include <stdbool.h>
#include <math.h>

enum mi8_location_source {
    MI8_LOCATION_NONE,
    MI8_LOCATION_WIFI,
    MI8_LOCATION_GNSS
};

static inline bool mi8_location_fresh(double now, double stamp, double lifetime)
{
    return isfinite(stamp) && stamp >= 0 && now >= stamp && now - stamp <= lifetime;
}

/* One device position is provided to locationd. Its native per-client
 * authorization is responsible for reduced/full-accuracy deliveries. */
static inline enum mi8_location_source mi8_location_source_for(
    bool enabled, bool wifi, double now, double gpsStamp, double wifiStamp)
{
    if (!enabled) return MI8_LOCATION_NONE;
    if (mi8_location_fresh(now, gpsStamp, 5)) return MI8_LOCATION_GNSS;
    if (wifi && mi8_location_fresh(now, wifiStamp, 100)) return MI8_LOCATION_WIFI;
    return MI8_LOCATION_NONE;
}

#endif
