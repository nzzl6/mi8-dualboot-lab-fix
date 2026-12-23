#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "geni_spi.h"

struct mock {
    uint32_t regs[0x1000 / 4], fifo[64];
    size_t head, tail, sent, length;
    uint64_t time;
    unsigned fail, stall;
};

static uint32_t read_reg(void *ctx, unsigned reg)
{
    struct mock *m = ctx;
    if (reg == 0x800) return 0;
    if (reg == 0x804) return (uint32_t)(m->head - m->tail);
    if (reg == 0x780) return m->fifo[m->tail++ % 64];
    return m->regs[reg / 4];
}

static void write_reg(void *ctx, unsigned reg, uint32_t value)
{
    struct mock *m = ctx;
    m->regs[reg / 4] = value;
    if (reg == 0x600) {
        assert(value == (3u << 27)); /* SPI_FULL_DUPLEX, not sequential TX_RX */
        assert(m->regs[0x26c / 4] == m->regs[0x270 / 4]);
        m->length = m->regs[0x26c / 4];
        m->sent = 0;
        m->head = m->tail = 0;
        m->regs[0x40 / 4] = 1;
        m->regs[0x610 / 4] = m->fail ? 8 : 0;
    } else if (reg == 0x700) {
        if (m->stall) return;
        assert(m->head - m->tail < 64);
        m->fifo[m->head++ % 64] = value ^ 0xaaaaaaaa;
        m->sent += 4;
        if (m->sent >= m->length) {
            m->regs[0x40 / 4] = 0;
            m->regs[0x610 / 4] = 1;
        }
    } else if (reg == 0x604) {
        m->regs[0x40 / 4] = 0;
    } else if (reg == 0x618) {
        m->regs[0x610 / 4] &= ~value;
    }
}

static uint64_t now_us(void *ctx) { return ((struct mock *)ctx)->time; }
static void delay_us(void *ctx, unsigned us) { ((struct mock *)ctx)->time += us; }

int main(void)
{
    struct mock m = {0};
    struct mi8_geni_spi spi = {&m, read_reg, write_reg, now_us, delay_us, 0, 0};
    assert(mi8_geni_spi_init(&spi) != 0);
    m.regs[0x68 / 4] = 0x100;
    m.regs[0xe24 / 4] = m.regs[0xe28 / 4] = (32u << 24) | (16u << 16);
    m.regs[0x48 / 4] = 0x11;
    m.regs[0x24 / 4] = m.regs[0x28 / 4] = 0x7f;
    m.regs[0x25c / 4] = 3;
    m.regs[0xe30 / 4] = 0xf;
    assert(mi8_geni_spi_init(&spi) == 0);
    assert(m.regs[0x224 / 4] == 1 && m.regs[0x230 / 4] == 4);
    assert(m.regs[0x25c / 4] == 2);
    uint8_t tx[511], rx[511];
    for (unsigned i = 0; i < sizeof(tx); i++) tx[i] = (uint8_t)i;
    assert(mi8_geni_spi_transfer(&spi, tx, rx, sizeof(tx)) == 0);
    for (unsigned i = 0; i < sizeof(tx); i++) assert(rx[i] == (uint8_t)(tx[i] ^ 0xaa));
    assert(mi8_geni_spi_transfer(&spi, tx, rx, 3) == 0);
    m.fail = 1;
    assert(mi8_geni_spi_transfer(&spi, tx, rx, 7) != 0 && !spi.usable);
    assert(mi8_geni_spi_transfer(&spi, tx, rx, 7) != 0);
    m.fail = 0;
    assert(mi8_geni_spi_init(&spi) == 0);
    m.stall = 1;
    assert(mi8_geni_spi_transfer(&spi, tx, rx, 7) != 0 && !spi.usable);
    puts("GENI FIFO: mode, packing, partial word, multi-FIFO, error and timeout passed");
    return 0;
}
