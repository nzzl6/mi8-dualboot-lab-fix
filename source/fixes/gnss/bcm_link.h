#ifndef MI8_GNSS_BCM_LINK_H
#define MI8_GNSS_BCM_LINK_H
#include "bcm_ssi.h"

#define BCM_LINK_RING_SIZE 32768

/* One serialized transport owner. External power and nstandby are managed
 * by the board driver, which calls reset after chip initialization/reset. */
struct bcm_link {
    void *context;
    int (*transfer)(void *, const uint8_t *, uint8_t *, size_t);
    int (*set_request)(void *, int);
    int (*response)(void *);
    int (*host_request)(void *);
    void (*delay_ms)(void *, unsigned);
    struct bcm_ssi ssi;
    uint8_t ring[BCM_LINK_RING_SIZE];
    size_t head, count;
    unsigned faulted;
};

enum bcm_result bcm_link_reset(struct bcm_link *link);
enum bcm_result bcm_link_write(struct bcm_link *link, const uint8_t *data, size_t size, size_t *sent);
/* Run receive under the same lock as SPI writes. Drain performs no I/O. */
enum bcm_result bcm_link_receive(struct bcm_link *link);
enum bcm_result bcm_link_drain(struct bcm_link *link, uint8_t *data, size_t capacity, size_t *received);
enum bcm_result bcm_link_read(struct bcm_link *link, uint8_t *data, size_t capacity, size_t *received);
#endif
