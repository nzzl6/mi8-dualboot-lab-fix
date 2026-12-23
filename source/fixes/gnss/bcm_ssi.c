// Wire format from dipper Android drivers/gps/bcm_gps_spi.c, default SSI parameters.
// This layer expects an awake MCU and a mode 3, CS0, byte-ordered SPI transport.
#include "bcm_ssi.h"

static size_t length16(const uint8_t *p)
{
    return p[0] | ((size_t)p[1] << 8);
}

enum bcm_result bcm_read_frame(struct bcm_ssi *bus)
{
    if (!bus || !bus->transfer || !bus->receive) return BCM_INVALID;
    bus->tx[0] = 0x70;
    bus->tx[1] = bus->tx[2] = 0;
    if (bus->transfer(bus->context, bus->tx, bus->rx, 3)) return BCM_IO_ERROR;
    size_t requested = length16(bus->rx + 1);
    if (!requested) requested = 254;
    if (requested > sizeof(bus->tx)-3) requested = sizeof(bus->tx)-3;
    for (size_t i = 0; i < requested; i++) bus->tx[3+i] = 0;
    if (bus->transfer(bus->context, bus->tx, bus->rx, requested+3)) return BCM_IO_ERROR;
    size_t actual = length16(bus->rx + 1);
    if (actual > requested) actual = requested;
    if (actual) bus->receive(bus->context, bus->rx+3, actual);
    return BCM_OK;
}

enum bcm_result bcm_write_frame(struct bcm_ssi *bus, const uint8_t *data,
                                size_t length, size_t *acknowledged)
{
    if (!acknowledged) return BCM_INVALID;
    *acknowledged = 0;
    if (!bus || !bus->transfer || !bus->receive || !data || !length ||
        length > sizeof(bus->tx)-5) return BCM_INVALID;
    for (unsigned attempt = 0; attempt < 3; attempt++) {
        size_t remaining = length - *acknowledged;
        bus->tx[0] = 0x58;
        bus->tx[1] = (uint8_t)remaining;
        bus->tx[2] = (uint8_t)(remaining >> 8);
        for (size_t i = 0; i < remaining; i++) bus->tx[3+i] = data[*acknowledged+i];
        bus->tx[3+remaining] = bus->tx[4+remaining] = 0;
        if (bus->transfer(bus->context, bus->tx, bus->rx, remaining+5)) return BCM_IO_ERROR;
        size_t accepted = length16(bus->rx+3+remaining);
        if (accepted > remaining) return BCM_BAD_ACK;
        *acknowledged += accepted;
        size_t incoming = length16(bus->rx+1);
        if (incoming > remaining) incoming = remaining;
        if (incoming) bus->receive(bus->context, bus->rx+3, incoming);
        if (*acknowledged == length) return BCM_OK;
    }
    return BCM_RETRY_LIMIT;
}
