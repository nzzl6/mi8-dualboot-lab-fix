#ifndef MI8_NMEA_H
#define MI8_NMEA_H
#include <stdbool.h>
struct observation {
    double latitude, longitude, hdop;
    char utc[16];
};
struct receiver {
    struct observation gga, rmc;
    char last[16];
};
bool mi8_fix(struct receiver *receiver, char *line, struct observation *fix);
#endif
