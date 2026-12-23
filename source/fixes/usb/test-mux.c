/* Exercise the same descriptor lookup as EP0 without touching hardware. */
#include <assert.h>
#include <stdio.h>
#include "hakios.dwc3.c"

int main(void)
{
    struct dwc3 device = { .mux = 1, .initialized = 1 };
    size_t length;
    for (int fs = 0; fs < 2; fs++) {
        for (int other = 0; other < 2; other++) {
            unsigned type = other ? 7 : 2;
            for (unsigned i = 0; i < 4; i++) {
                const uint8_t *p = dwc3_descriptor(&device, type, i, fs, &length);
                assert(p && length == 41 && p[1] == type && p[2] == length);
                assert(p[4] == 2 && p[5] == i + 1 && p[20] == 1 && p[22] == 2);
                assert(p[23] == 0xff && p[24] == 0xfe && p[25] == 2);
                for (int ep = 27; ep <= 34; ep += 7) {
                    assert(p[ep+2] == (ep == 27 ? 2 : 0x82) && p[ep+3] == 2);
                    assert((p[ep+4] + 256*p[ep+5]) == ((other ^ fs) ? 64 : 512));
                }
            }
            assert(!dwc3_descriptor(&device, type, 4, fs, &length) && length == 0);
        }
    }
    puts("PASS 16 mux configurations, bulk sizes/directions, invalid indices");
}
