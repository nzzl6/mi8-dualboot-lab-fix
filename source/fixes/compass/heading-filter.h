#ifndef M8_HEADING_FILTER_H
#define M8_HEADING_FILTER_H

#include <math.h>

#define M8_HEADING_DEADBAND 2.0     /* degrees of hysteresis against stationary jitter */

typedef struct {
    double angle;
    double time;
    int initialized;
} M8HeadingFilter;

static inline double m8_filter_heading(M8HeadingFilter *filter, double heading, double time) {
    heading = fmod(heading + 360.0, 360.0);
    if (!filter->initialized || time < filter->time) {
        *filter = (M8HeadingFilter){heading, time, 1};
        return filter->angle;
    }
    const double elapsed = time - filter->time;
    if (elapsed <= 0.0) return filter->angle;

    /*
     * Smoothing only: the raw heading goes straight into a plain first-order
     * low-pass in continuous time (tau 0.12 s), with the change per update
     * capped at 15 degrees (300 deg/s at 20 Hz). There is no median / spike
     * gate and no error-dependent speed-up; the cap only limits how fast the
     * smoothed value can move.
     */
    const double raw_error = remainder(heading - filter->angle, 360.0);
    /*
     * Common compass filtering uses a small angular deadband (hysteresis):
     * sensor noise of a degree or two must not move the displayed heading.
     * Only the part of the error beyond the deadband drives the low-pass, so
     * a real turn starts smoothly and stationary jitter is held exactly.
     */
    if (fabs(raw_error) <= M8_HEADING_DEADBAND) {
        filter->time = time;
        return filter->angle;
    }
    const double error = raw_error - copysign(M8_HEADING_DEADBAND, raw_error);
    double change = (1.0 - exp(-elapsed / 0.12)) * error;
    if (change > 15.0) change = 15.0;
    if (change < -15.0) change = -15.0;
    filter->angle = fmod(filter->angle + change + 360.0, 360.0);
    filter->time = time;
    return filter->angle;
}

#endif
