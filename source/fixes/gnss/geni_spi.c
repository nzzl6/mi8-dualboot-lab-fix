/* SDM845 GENI SPI, polled FIFO mode. Register semantics are documented in
 * Linux drivers/spi/spi-geni-qcom.c and include/linux/soc/qcom/geni-se.h.
 * Chip select 0, mode 3, eight-bit MSB-first words. The caller supplies
 * a board-verified clock source no faster than the receiver permits. */
#include "geni_spi.h"

enum {
    OUTPUT_CTRL = 0x24, CGC_CTRL = 0x28,
    STATUS = 0x40, CLOCK = 0x48, IF_DISABLE = 0x64, FW_REV = 0x68,
    CLOCK_SEL = 0x7c, CPHA = 0x224, LOOPBACK = 0x22c, CPOL = 0x230,
    CS_INV = 0x24c, CS_SEL = 0x250, BYTE_GRAN = 0x254, DMA_MODE = 0x258,
    TRANS_CONFIG = 0x25c, TX_PACK0 = 0x260, TX_PACK1 = 0x264,
    WORD_LEN = 0x268, TX_LEN = 0x26c, RX_LEN = 0x270,
    RX_PACK0 = 0x284, RX_PACK1 = 0x288, M_CMD = 0x600, M_CTRL = 0x604,
    M_IRQ = 0x610, M_IRQ_ENABLE = 0x614, M_CLEAR = 0x618,
    TX_FIFO = 0x700, RX_FIFO = 0x780, TX_COUNT = 0x800, RX_COUNT = 0x804,
    TX_WM = 0x80c, RX_WM = 0x810, RX_RFR = 0x814, GSI_EVENT = 0xe18,
    SE_IRQ_ENABLE = 0xe1c, HW_PARAM = 0xe24, RX_HW_PARAM = 0xe28,
    DMA_GENERAL = 0xe30
};

#define CMD_DONE 1u
#define CMD_ACTIVE 1u
#define CMD_ERROR 0x3300000eu
#define RX_WORDS 0x01ffffffu

static uint32_t rd(struct mi8_geni_spi *s, unsigned reg)
{
    return s->read(s->context, reg);
}
static void wr(struct mi8_geni_spi *s, unsigned reg, uint32_t value)
{
    s->write(s->context, reg, value);
}

int mi8_geni_spi_init(struct mi8_geni_spi *s)
{
    if (!s || !s->read || !s->write || !s->now_us || !s->delay_us) return -1;
    s->usable = 0;
    if ((rd(s, FW_REV) >> 8 & 0xff) != 1 || (rd(s, IF_DISABLE) & 1) ||
        (rd(s, STATUS) & CMD_ACTIVE)) return -1;
    uint32_t tx = rd(s, HW_PARAM), rx = rd(s, RX_HW_PARAM);
    s->fifo_words = (tx >> 16) & 0x3f;
    unsigned rx_words = (rx >> 16) & 0x3f;
    if (s->fifo_words < 4 || rx_words < 4 || (tx >> 24 & 0x3f) != 32 ||
        (rx >> 24 & 0x3f) != 32) return -1;
    if ((rd(s, TX_COUNT) & 0x0fffffff) || (rd(s, RX_COUNT) & RX_WORDS)) return -1;

    /* XBL already programmed the serial engine. On dipper, writing either
     * FORCE_DEFAULT or SER_M_CLK_CFG stalled the bus. Keep those intact and
     * refuse an uninitialized engine until the clock/reset path is solved. */
    if (!(rd(s, CLOCK) & 1u) || (rd(s, CLOCK_SEL) & 7u) != 0 ||
        (rd(s, CGC_CTRL) & 0x7fu) != 0x7fu ||
        (rd(s, DMA_GENERAL) & 0x0fu) != 0x0fu ||
        (rd(s, OUTPUT_CTRL) & 0x7fu) != 0x7fu) return -1;
    wr(s, GSI_EVENT, 0);
    wr(s, SE_IRQ_ENABLE, 0);
    /* Latch command completion and failure locally without routing a new
     * interrupt into XNU until the board driver owns the SPI IRQ. */
    wr(s, M_IRQ_ENABLE, CMD_DONE | CMD_ERROR | 0x30u);
    wr(s, M_CLEAR, 0xffffffffu);
    wr(s, DMA_MODE, rd(s, DMA_MODE) & ~1u);
    wr(s, TX_WM, 0);
    wr(s, RX_WM, rx_words - 3);
    wr(s, RX_RFR, rx_words - 2);
    wr(s, CPHA, 1);
    wr(s, CPOL, 4);
    wr(s, LOOPBACK, 0);
    wr(s, CS_SEL, 0);
    wr(s, CS_INV, 0);
    wr(s, TRANS_CONFIG, rd(s, TRANS_CONFIG) & ~1u); /* CS_TOGGLE is bit 0 on SDM845. */
    wr(s, WORD_LEN, 4);
    /* Four 8-bit words per FIFO word, each emitted MSB first. */
    uint32_t v0 = (7u << 5) | 0x1e, v1 = (15u << 5) | 0x1e;
    uint32_t v2 = (23u << 5) | 0x1e, v3 = (31u << 5) | 0x1f;
    uint32_t pack0 = v0 | (v1 << 10), pack1 = v2 | (v3 << 10);
    wr(s, TX_PACK0, pack0);
    wr(s, TX_PACK1, pack1);
    wr(s, RX_PACK0, pack0);
    wr(s, RX_PACK1, pack1);
    wr(s, BYTE_GRAN, 0);
    s->usable = 1;
    return 0;
}

static void stop_command(struct mi8_geni_spi *s)
{
    /* A partially executed SSI transaction may not be safe to retry. */
    s->usable = 0;
    wr(s, M_CTRL, 4);
    uint64_t start = s->now_us(s->context);
    while ((rd(s, STATUS) & CMD_ACTIVE) && s->now_us(s->context) - start < 10000)
        s->delay_us(s->context, 5);
    if (rd(s, STATUS) & CMD_ACTIVE) {
        wr(s, M_CTRL, 2);
        start = s->now_us(s->context);
        while ((rd(s, STATUS) & CMD_ACTIVE) && s->now_us(s->context) - start < 10000)
            s->delay_us(s->context, 5);
    }
    wr(s, M_CLEAR, 0xffffffffu);
}

int mi8_geni_spi_transfer(void *context, const uint8_t *tx, uint8_t *rx, size_t size)
{
    struct mi8_geni_spi *s = context;
    if (!s || !s->usable || !tx || !rx || !size || size > 16384 ||
        (rd(s, STATUS) & CMD_ACTIVE)) return -1;
    wr(s, M_CLEAR, 0xffffffffu);
    wr(s, TX_LEN, (uint32_t)size);
    wr(s, RX_LEN, (uint32_t)size);
    wr(s, M_CMD, 3u << 27); /* SPI_FULL_DUPLEX clocks RX during TX. */

    size_t sent = 0, received = 0;
    uint64_t start = s->now_us(s->context);
    for (;;) {
        uint32_t irq = rd(s, M_IRQ);
        if (irq & CMD_ERROR) break;
        unsigned available = rd(s, RX_COUNT) & RX_WORDS;
        if (available > 64 || available > (size - received + 3) / 4) break;
        while (available--) {
            uint32_t word = rd(s, RX_FIFO);
            for (unsigned i = 0; i < 4 && received < size; ++i)
                rx[received++] = (uint8_t)(word >> (i * 8));
        }
        if (irq & CMD_DONE) {
            wr(s, M_CLEAR, CMD_DONE);
            if (sent == size && received == size && !(rd(s, STATUS) & CMD_ACTIVE)) return 0;
            break;
        }
        unsigned used = rd(s, TX_COUNT) & 0x0fffffff;
        if (used > s->fifo_words) break;
        while (used < s->fifo_words - 1 && sent < size) {
            uint32_t word = 0;
            for (unsigned i = 0; i < 4 && sent < size; ++i)
                word |= (uint32_t)tx[sent++] << (i * 8);
            wr(s, TX_FIFO, word);
            ++used;
        }
        if (s->now_us(s->context) - start >= 200000) break;
        s->delay_us(s->context, 1);
    }
    stop_command(s);
    return -1;
}
