#include "nmea.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool decimal(const char *text, double *value)
{
    if (!*text || strspn(text, "0123456789.") != strlen(text)) return false;
    char *end;
    *value = strtod(text, &end);
    return !*end && isfinite(*value);
}

static bool coordinate(const char *text, const char *hemisphere, bool lat, double *result)
{
    double raw;
    if (!decimal(text, &raw) || strlen(hemisphere) != 1 ||
        strspn(text, "0123456789") != (lat ? 4 : 5)) return false;
    double degrees = floor(raw / 100);
    double minutes = raw - degrees * 100;
    double angle = degrees + minutes / 60;
    if (minutes >= 60 || angle > (lat ? 90 : 180)) return false;
    if (*hemisphere == (lat ? 'S' : 'W')) angle = -angle;
    else if (*hemisphere != (lat ? 'N' : 'E')) return false;
    *result = angle;
    return true;
}

/* Accept a fix only when two independent sentence types agree on the epoch. */
bool mi8_fix(struct receiver *r, char *line, struct observation *fix)
{
    line[strcspn(line, "\r\n")] = 0;
    char *star = strchr(line, '*');
    if (*line != '$' || !star || strlen(star+1) != 2 ||
        strspn(star+1, "0123456789abcdefABCDEF") != 2) return false;
    unsigned check = 0;
    for (char *p = line+1; p < star; p++) check ^= (unsigned char)*p;
    if (check != strtoul(star+1, NULL, 16)) return false;
    *star = 0;
    char *field[16], *cursor = line+1;
    size_t count = 0;
    while (cursor && count < 16) field[count++] = strsep(&cursor, ",");
    if (count < 10) return false;
    bool gga = !strcmp(field[0], "GPGGA") || !strcmp(field[0], "GNGGA");
    if (!gga && strcmp(field[0], "GPRMC") && strcmp(field[0], "GNRMC")) return false;
    struct observation *item = gga ? &r->gga : &r->rmc;
    item->utc[0] = 0;
    double utc;
    if (!decimal(field[1], &utc) || strlen(field[1]) >= sizeof(item->utc) ||
        strspn(field[1], "0123456789") != 6 || utc >= 240000 ||
        (int)utc / 100 % 100 >= 60 || (int)utc % 100 >= 60) return false;
    if (gga) {
        if (strlen(field[6]) != 1 || !strchr("1245", field[6][0]) ||
            !decimal(field[8], &item->hdop) || item->hdop <= 0 || item->hdop >= 99) return false;
    } else if (strcmp(field[2], "A")) return false;
    int i = gga ? 2 : 3;
    if (!coordinate(field[i], field[i+1], true, &item->latitude) ||
        !coordinate(field[i+2], field[i+3], false, &item->longitude)) return false;
    strcpy(item->utc, field[1]);
    if (strcmp(r->gga.utc, r->rmc.utc) || !strcmp(item->utc, r->last) ||
        fabs(r->gga.latitude-r->rmc.latitude) > 0.000001 ||
        fabs(r->gga.longitude-r->rmc.longitude) > 0.000001) return false;
    *fix = r->gga;
    strcpy(r->last, item->utc);
    return true;
}
