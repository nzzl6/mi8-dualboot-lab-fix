#include "bcm_link.h"

static int transfer(void *context, const uint8_t *tx, uint8_t *rx, size_t size)
{
    struct bcm_link *link = context;
    return link->transfer(link->context, tx, rx, size);
}

static void receive(void *context, const uint8_t *bytes, size_t size)
{
    struct bcm_link *link = context;
    if (size > sizeof(link->ring) - link->count) {
        link->faulted = 1;
        return;
    }
    size_t tail = (link->head + link->count) % sizeof(link->ring);
    for (size_t i = 0; i < size; ++i) link->ring[(tail + i) % sizeof(link->ring)] = bytes[i];
    link->count += size;
}

enum bcm_result bcm_link_reset(struct bcm_link *link)
{
    if (!link || !link->transfer || !link->set_request || !link->response ||
        !link->host_request || !link->delay_ms) return BCM_INVALID;
    link->faulted = 1;
    if (link->set_request(link->context, 0)) return BCM_IO_ERROR;
    link->head = link->count = 0;
    link->ssi.context = link;
    link->ssi.transfer = transfer;
    link->ssi.receive = receive;
    link->faulted = 0;
    return BCM_OK;
}

static enum bcm_result wake(struct bcm_link *link)
{
    if (link->set_request(link->context, 1)) return BCM_IO_ERROR;
    /* Stock driver waits for MCU_RESP, pulsing MCU_REQ at 400ms intervals. */
    for (unsigned i = 0; i < 100; ++i) {
        int level = link->response(link->context);
        if (level < 0) return BCM_IO_ERROR;
        if (level) return BCM_OK;
        link->delay_ms(link->context, 20);
        if (i == 19 || i == 39 || i == 59) {
            if (link->set_request(link->context, 0)) return BCM_IO_ERROR;
            link->delay_ms(link->context, 20);
            if (link->set_request(link->context, 1)) return BCM_IO_ERROR;
        }
    }
    return BCM_RETRY_LIMIT;
}

static enum bcm_result finish(struct bcm_link *link, enum bcm_result status)
{
    if (link->set_request(link->context, 0) || link->faulted) status = BCM_IO_ERROR;
    if (status != BCM_OK) link->faulted = 1;
    return status;
}

enum bcm_result bcm_link_write(struct bcm_link *link, const uint8_t *data, size_t size, size_t *sent)
{
    if (!sent) return BCM_INVALID;
    *sent = 0;
    if (!link || !data || !size || size > sizeof(link->ssi.tx) - 5) return BCM_INVALID;
    if (link->faulted || link->ssi.context != link) return BCM_IO_ERROR;
    enum bcm_result status = wake(link);
    if (status == BCM_OK) status = bcm_write_frame(&link->ssi, data, size, sent);
    return finish(link, status);
}

enum bcm_result bcm_link_read(struct bcm_link *link, uint8_t *data, size_t capacity, size_t *received)
{
    if (!received) return BCM_INVALID;
    *received = 0;
    if (!link || !data || !capacity) return BCM_INVALID;
    if (link->faulted || link->ssi.context != link) return BCM_IO_ERROR;
    enum bcm_result status = bcm_link_receive(link);
    if (status != BCM_OK) return status;
    return bcm_link_drain(link, data, capacity, received);
}

enum bcm_result bcm_link_receive(struct bcm_link *link)
{
    if (!link || link->faulted || link->ssi.context != link) return BCM_IO_ERROR;
    if (link->count) return BCM_OK;
    int pending = link->host_request(link->context);
    if (pending < 0) return finish(link, BCM_IO_ERROR);
    if (!pending) return BCM_OK;
    enum bcm_result status = wake(link);
    if (status == BCM_OK) status = bcm_read_frame(&link->ssi);
    return finish(link, status);
}

enum bcm_result bcm_link_drain(struct bcm_link *link, uint8_t *data, size_t capacity, size_t *received)
{
    if (!received) return BCM_INVALID;
    *received = 0;
    if (!link || !data || !capacity) return BCM_INVALID;
    size_t size = capacity < link->count ? capacity : link->count;
    for (size_t i = 0; i < size; ++i) data[i] = link->ring[(link->head + i) % sizeof(link->ring)];
    link->head = (link->head + size) % sizeof(link->ring);
    link->count -= size;
    *received = size;
    return BCM_OK;
}
