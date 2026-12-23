#include "magnetic-declination.h"
#include <math.h>

struct WMMCoefficient {
    int n, m;
    double g, h, dg, dh;
};
#include "wmm2025.inc"

/* The WMM spherical-harmonic field, using Schmidt quasi-normalized
 * associated Legendre functions without the Condon-Shortley phase.
 * See NOAA WMM2025 technical report, section 1.2. */
bool m8_magnetic_declination(double latitude, double longitude,
    double altitude_km, double year, double *declination)
{
    const double rad = 0.017453292519943295;
    const double a = 6378.137, e2 = 0.00669437999014, reference = 6371.2;
    if (!declination || !isfinite(latitude) || !isfinite(longitude) ||
        !isfinite(altitude_km) || !isfinite(year) ||
        fabs(latitude) > 89.999 || fabs(longitude) > 360 ||
        altitude_km < -1 || altitude_km > 850 || year < 2025 || year >= 2030)
        return false;

    double phi = latitude * rad, lambda = longitude * rad;
    double normal = a / sqrt(1 - e2 * sin(phi) * sin(phi));
    double x = (normal + altitude_km) * cos(phi);
    double z = (normal * (1 - e2) + altitude_km) * sin(phi);
    double radius = hypot(x, z), geocentric = atan2(z, x);
    double st = cos(geocentric), ct = sin(geocentric);
    double p[13][13] = {{0}}, dp[13][13] = {{0}};
    p[0][0] = 1;
    for (int m = 0; m <= 12; ++m) {
        if (m) {
            p[m][m] = (2*m-1) * st * p[m-1][m-1];
            dp[m][m] = (2*m-1) * (ct*p[m-1][m-1] + st*dp[m-1][m-1]);
        }
        if (m < 12) {
            p[m+1][m] = (2*m+1) * ct * p[m][m];
            dp[m+1][m] = (2*m+1) * (-st*p[m][m] + ct*dp[m][m]);
        }
        for (int n = m+2; n <= 12; ++n) {
            p[n][m] = ((2*n-1)*ct*p[n-1][m] - (n+m-1)*p[n-2][m])/(n-m);
            dp[n][m] = ((2*n-1)*(-st*p[n-1][m]+ct*dp[n-1][m]) -
                (n+m-1)*dp[n-2][m])/(n-m);
        }
    }

    double br = 0, bt = 0, bp = 0, elapsed = year - 2025;
    for (unsigned i = 0; i < sizeof(wmm2025)/sizeof(wmm2025[0]); ++i) {
        struct WMMCoefficient c = wmm2025[i];
        int n = c.n, m = c.m;
        double norm = m ? 2 : 1;
        for (int k = n-m+1; k <= n+m; ++k) norm /= k;
        norm = sqrt(norm);
        double power = pow(reference/radius, n+2) * norm;
        double g = c.g + elapsed*c.dg, h = c.h + elapsed*c.dh;
        double cs = cos(m*lambda), sn = sin(m*lambda);
        double harmonic = g*cs + h*sn;
        br += (n+1)*power*harmonic*p[n][m];
        bt -= power*harmonic*dp[n][m];
        bp += power*m*(g*sn-h*cs)*p[n][m]/st;
    }
    double north = -bt*cos(phi-geocentric) - br*sin(phi-geocentric);
    if (hypot(north, bp) < 2000) return false; /* polar blackout zone */
    *declination = atan2(bp, north)/rad;
    return isfinite(*declination);
}
