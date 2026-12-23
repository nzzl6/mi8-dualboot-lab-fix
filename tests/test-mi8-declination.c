#include "../source/fixes/compass/magnetic-declination.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    double d;
    /* NOAA WMM2025 published test values, degrees east. */
    assert(m8_magnetic_declination(80, 0, 0, 2025, &d) && fabs(d-1.28)<0.02);
    assert(m8_magnetic_declination(0, 120, 0, 2025, &d) && fabs(d-(-0.16))<0.02);
    assert(m8_magnetic_declination(-80, 240, 0, 2025, &d) && fabs(d-68.78)<0.02);
    assert(m8_magnetic_declination(80, 0, 100, 2027.5, &d) && fabs(d-2.16)<0.02);
    assert(!m8_magnetic_declination(0, 0, 0, 2030, &d));
    assert(!m8_magnetic_declination(90, 0, 0, 2026, &d));
    puts("WMM2025 declination reference values passed");
    return 0;
}
