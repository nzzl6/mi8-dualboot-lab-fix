#include "location-policy.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    assert(mi8_location_source_for(false, true, 100, 99, 95) == MI8_LOCATION_NONE);
    assert(mi8_location_source_for(true, true, 100, -1, 99) == MI8_LOCATION_WIFI);
    assert(mi8_location_source_for(true, true, 100, 99, 99) == MI8_LOCATION_GNSS);
    assert(mi8_location_source_for(true, true, 105, 100, 90) == MI8_LOCATION_GNSS);
    assert(mi8_location_source_for(true, true, 106, 100, 90) == MI8_LOCATION_WIFI);
    assert(mi8_location_source_for(true, true, 107, 107, 90) == MI8_LOCATION_GNSS);
    assert(mi8_location_source_for(true, true, 191, 107, 90) == MI8_LOCATION_NONE);
    assert(mi8_location_source_for(true, false, 100, -1, 99) == MI8_LOCATION_NONE);
    assert(mi8_location_source_for(true, false, 100, 99, -1) == MI8_LOCATION_GNSS);
    assert(mi8_location_source_for(true, true, 100, 101, 99) == MI8_LOCATION_WIFI);
    assert(mi8_location_source_for(true, true, 100, NAN, NAN) == MI8_LOCATION_NONE);
    puts("Location source priority, expiry, Wi-Fi loss and disabled services passed");
    return 0;
}
