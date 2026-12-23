#ifndef MI8_GNSS_GENI_SPI_H
#define MI8_GNSS_GENI_SPI_H
#include <stddef.h>
#include <stdint.h>

/* The caller owns the powered GENI engine and serializes all operations. */
struct mi8_geni_spi {
    void *context;
    uint32_t (*read)(void *, unsigned);
    void (*write)(void *, unsigned, uint32_t);
    uint64_t (*now_us)(void *);
    void (*delay_us)(void *, unsigned);
    unsigned fifo_words;
    unsigned usable;
};

int mi8_geni_spi_init(struct mi8_geni_spi *spi);
int mi8_geni_spi_transfer(void *context, const uint8_t *tx, uint8_t *rx, size_t size);
#endif
