#ifndef MI8_MAGNETIC_DECLINATION_H
#define MI8_MAGNETIC_DECLINATION_H
#include <stdbool.h>

/* WMM2025 declination: degrees east of true north. */
bool m8_magnetic_declination(double latitude, double longitude,
    double altitude_km, double year, double *declination);
#endif
