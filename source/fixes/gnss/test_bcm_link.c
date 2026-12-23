#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "bcm_link.h"

struct mock { int request, response, pending, failed; unsigned calls, ms; };
static int request(void *ctx, int level) { ((struct mock *)ctx)->request = level; return 0; }
static int response(void *ctx) { return ((struct mock *)ctx)->response; }
static int host_request(void *ctx) { return ((struct mock *)ctx)->pending; }
static void delay_ms(void *ctx, unsigned ms) { ((struct mock *)ctx)->ms += ms; }

static int transfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t size)
{
    struct mock *m = ctx;
    assert(m->request == 1);
    ++m->calls;
    if (m->failed) return -1;
    memset(rx, 0, size);
    if (tx[0] == 0x58) {
        rx[size - 2] = (uint8_t)(size - 5);
        rx[1] = 2;
        rx[3] = 0x11;
        rx[4] = 0x22;
    } else if (tx[0] == 0x70) {
        rx[1] = 3;
        if (size > 3) {
            rx[3] = 0x33;
            rx[4] = 0x44;
            rx[5] = 0x55;
            m->pending = 0;
        }
    } else assert(0);
    return 0;
}

int main(void)
{
    struct mock mock = {.response = 1};
    static struct bcm_link link;
    link.context = &mock;
    link.transfer = transfer;
    link.set_request = request;
    link.response = response;
    link.host_request = host_request;
    link.delay_ms = delay_ms;
    assert(bcm_link_reset(&link) == BCM_OK);
    uint8_t tx[] = { 1, 2, 3 }, rx[7] = {0};
    size_t size;
    assert(bcm_link_write(&link, tx, sizeof(tx), &size) == BCM_OK && size == 3 && !mock.request);
    assert(bcm_link_read(&link, rx, 1, &size) == BCM_OK && size == 1 && rx[0] == 0x11);
    assert(bcm_link_read(&link, rx, sizeof(rx), &size) == BCM_OK && size == 1 && rx[0] == 0x22);
    assert(bcm_link_read(&link, rx, sizeof(rx), &size) == BCM_OK && size == 0);
    mock.pending = 1;
    assert(bcm_link_read(&link, rx, sizeof(rx), &size) == BCM_OK && size == 3);
    assert(rx[0] == 0x33 && rx[1] == 0x44 && rx[2] == 0x55 && !mock.request);
    mock.response = 0;
    unsigned before = mock.calls;
    assert(bcm_link_write(&link, tx, sizeof(tx), &size) == BCM_RETRY_LIMIT);
    assert(!mock.request && mock.calls == before && link.faulted && mock.ms >= 2000);
    assert(bcm_link_write(&link, tx, sizeof(tx), &size) == BCM_IO_ERROR);
    assert(bcm_link_reset(&link) == BCM_OK);
    mock.response = 1;
    mock.failed = 1;
    assert(bcm_link_write(&link, tx, sizeof(tx), &size) == BCM_IO_ERROR && !mock.request && link.faulted);
    puts("BCM link: wake, ring, idle read, timeout, reset, transport error passed");
    return 0;
}
