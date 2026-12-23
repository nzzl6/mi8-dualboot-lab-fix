#ifndef DIPPER_BCM_SSI_H
#define DIPPER_BCM_SSI_H
#include <stdint.h>
#include <stddef.h>

// Allocate off the kernel stack. The board driver serializes all calls.
struct bcm_ssi {
    void *context;
    int (*transfer)(void *, const uint8_t *, uint8_t *, size_t);
    void (*receive)(void *, const uint8_t *, size_t);
    uint8_t tx[16384], rx[16384];
};

enum bcm_result { BCM_OK, BCM_INVALID, BCM_IO_ERROR, BCM_BAD_ACK, BCM_RETRY_LIMIT };
enum bcm_result bcm_read_frame(struct bcm_ssi *bus);
// On transport error the last transfer may have reached the chip. Resync before retrying.
enum bcm_result bcm_write_frame(struct bcm_ssi *bus, const uint8_t *data,
                                size_t length, size_t *acknowledged);
#endif
