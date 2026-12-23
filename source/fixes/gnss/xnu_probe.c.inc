/* Dipper GNSS serial engine. The boot argument explicitly requests a
 * reversible clock/firmware probe (1) or a local SPI loopback (2).
 * No external chip select or GNSS GPIO/rail is changed here. */
#include "mi8_gnss_geni_spi.h"

#define MI8_GNSS_SE_PHYS 0x00890000UL
#define MI8_GNSS_SE_SIZE 0x4000UL
#define MI8_GNSS_GCC_VOTE 0x5200c
/* Dipper DT clocks 0x54, 0x6c, 0x6d are Wrap0 S4, Wrap0 M/S AHB. */
#define MI8_GNSS_GCC_RCG 0x174f4
#define MI8_GNSS_SE_VOTE (1u << 14)
#define MI8_GNSS_GCC_VOTES ((1u << 6) | (1u << 7) | MI8_GNSS_SE_VOTE)
#define MI8_GNSS_S4_CBCR 0x174f0
#define MI8_GNSS_M_AHB_CBCR 0x17004
#define MI8_GNSS_S_AHB_CBCR 0x17008

static unsigned mi8_gnss_trace_budget;

static uint32_t mi8_gnss_mmio_read(void *ctx, unsigned reg)
{
    if (mi8_gnss_trace_budget) {
        --mi8_gnss_trace_budget;
        say("mi8gnss: read reg=%#x\n", reg);
        uint32_t value = rd((vm_offset_t)ctx + reg);
        say("mi8gnss: read reg=%#x value=%#x\n", reg, value);
        return value;
    }
    return rd((vm_offset_t)ctx + reg);
}

static void mi8_gnss_mmio_write(void *ctx, unsigned reg, uint32_t value)
{
    if (mi8_gnss_trace_budget) {
        --mi8_gnss_trace_budget;
        say("mi8gnss: write reg=%#x value=%#x\n", reg, value);
    }
    wr((vm_offset_t)ctx + reg, value);
    settle();
}

static uint64_t mi8_gnss_time(__unused void *ctx) { return now_us(); }
static void mi8_gnss_delay(__unused void *ctx, unsigned us) { delay(us); }

static bool mi8_gnss_clock_update(vm_offset_t clock, uint32_t config)
{
    wr(clock + 4, config);
    wr(clock, rd(clock) | 1u);
    for (unsigned i = 0; i < 1000; ++i) {
        if (!(rd(clock) & 1u)) return true;
        delay(10);
    }
    return false;
}

static void mi8_gnss_probe(unsigned stage)
{
    static const unsigned registers[] = {
        0x48, 0x7c, 0x24, 0x28, 0x224, 0x22c, 0x230, 0x24c, 0x250, 0x254, 0x258,
        0x25c, 0x260, 0x264, 0x268, 0x26c, 0x270, 0x284, 0x288,
        0x614, 0x80c, 0x810, 0x814, 0xe18, 0xe1c, 0xe30
    };
    uint32_t saved[sizeof(registers) / sizeof(registers[0])];
    vm_offset_t clocks = gcc(), se = 0;
    if (!clocks) return;
    uint32_t vote = rd(clocks + MI8_GNSS_GCC_VOTE);
    vm_offset_t rcg = clocks + MI8_GNSS_GCC_RCG;
    uint32_t config = rd(rcg + 4);
    /* Do not modify a serial engine already owned by a running driver. */
    if (vote & MI8_GNSS_SE_VOTE) {
        say("mi8gnss: SE4 clock already voted; probe refused\n");
        return;
    }
    /* 19.2 MHz XO divided by two. The boot firmware's GENI divider stays
     * enabled and untouched; even at divide-by-one SCLK is <= 12 MHz. */
    bool configured = mi8_gnss_clock_update(rcg, (config & ~0x371fu) | 3u);
    if (!configured) goto restore;
    wr(clocks + MI8_GNSS_GCC_VOTE, vote | MI8_GNSS_GCC_VOTES);
    for (unsigned i = 0; i < 1000; ++i) {
        if (!((rd(clocks + MI8_GNSS_S4_CBCR) | rd(clocks + MI8_GNSS_M_AHB_CBCR) |
               rd(clocks + MI8_GNSS_S_AHB_CBCR)) & (1u << 31))) break;
        delay(10);
    }
    if ((rd(clocks + MI8_GNSS_S4_CBCR) | rd(clocks + MI8_GNSS_M_AHB_CBCR) |
         rd(clocks + MI8_GNSS_S_AHB_CBCR)) & (1u << 31)) {
        say("mi8gnss: SE4 clock halted\n");
        goto restore;
    }
    se = ml_io_map_unmappable(MI8_GNSS_SE_PHYS, MI8_GNSS_SE_SIZE, VM_WIMG_IO);
    if (!se) goto restore;
    say("mi8gnss: stage=%u fw=%#x interface=%#x status=%#x txhw=%#x rxhw=%#x\n",
        stage, rd(se + 0x68), rd(se + 0x64), rd(se + 0x40),
        rd(se + 0xe24), rd(se + 0xe28));
    say("mi8gnss: Wrap0 S4 RCG=%#x clock=%#x CBCR=%#x\n",
        rd(rcg + 4), rd(se + 0x60), rd(clocks + MI8_GNSS_S4_CBCR));
    if (stage == 2 && !(rd(se + 0x40) & 1u)) {
        /* An inactive, unowned SPI engine is required before loopback. */
        for (unsigned i = 0; i < sizeof(registers) / sizeof(registers[0]); i++) {
            saved[i] = rd(se + registers[i]);
            say("mi8gnss: snapshot reg=%#x value=%#x\n", registers[i], saved[i]);
        }
        say("mi8gnss: register snapshot complete\n");
        struct mi8_geni_spi spi = {
            .context = (void *)se, .read = mi8_gnss_mmio_read,
            .write = mi8_gnss_mmio_write, .now_us = mi8_gnss_time,
            .delay_us = mi8_gnss_delay,
        };
        mi8_gnss_trace_budget = 64;
        int result = mi8_geni_spi_init(&spi);
        say("mi8gnss: FIFO init result=%d\n", result);
        uint8_t tx[7] = { 0x70, 0x12, 0xa5, 0x34, 0x81, 0x09, 0x80 }, rx[7] = {0};
        if (!result) {
            wr(se + 0x22c, 1);
            result = mi8_geni_spi_transfer(&spi, tx, rx, sizeof(tx));
            if (!result && memcmp(tx, rx, sizeof(tx))) result = -1;
        }
        if (!(rd(se + 0x40) & 1u)) {
            for (unsigned i = 0; i < sizeof(registers) / sizeof(registers[0]); i++)
                if (rd(se + registers[i]) != saved[i]) wr(se + registers[i], saved[i]);
        } else {
            say("mi8gnss: active command after abort; engine not reused\n");
        }
        say("mi8gnss: internal SPI loopback result=%d\n", result);
    }
restore:
    if (se) ml_io_unmap(se, MI8_GNSS_SE_SIZE);
    uint32_t current = rd(clocks + MI8_GNSS_GCC_VOTE);
    wr(clocks + MI8_GNSS_GCC_VOTE, current & ~(MI8_GNSS_GCC_VOTES & ~vote));
    bool restored = mi8_gnss_clock_update(rcg, config);
    say("mi8gnss: stage=%u end clock_restore=%u\n", stage, restored ? 1 : 0);
}
