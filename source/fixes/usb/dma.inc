/* Dipper only. Firmware uses SMR6 -> CB4. Leave its translations intact.
 * Program one otherwise unused stage-1 context before other rproc clients start.
 * CB42/43/44 are reserved for camera, audio and WLAN. */
#define USB_CB 41u
#define USB_CTX (0x40000u + 4096u * USB_CB)
/* Dipper's camera and audio drivers observe bit 10 on idle configured banks. */
#define USB_FSR_IDLE 0x400u
#define USB_ROUTE (0xc00u + 4u * 6)
#define USB_IOVA 0x40000000u
static uint64_t usb_pt[3][512] __attribute__((aligned(16384)));
static const unsigned usb_regs[] = {
    0x1000 + USB_CB * 4, 0x1800 + USB_CB * 4,
    USB_CTX + 0x20, USB_CTX + 0x24, USB_CTX + 0x10, USB_CTX + 0x30,
    USB_CTX + 0x28, USB_CTX + 0x2c, USB_CTX + 0x38, USB_CTX + 0x3c, USB_CTX
};
static uint32_t usb_saved[11];
static unsigned usb_changed;

/* EFI has surrendered the link. Drain its events before changing any DMA route.
 * The regular DWC3 poller owns subsequent disconnect/reset events. */
static bool
usb_finish_handoff(void)
{
    unsigned rings = (rd(dwc, 0xc144) >> 15) & 63;
    if (!rings || rings > 32 || rd(dwc, 0xc120) != 0x5533300a)
        return false;
    uint32_t ctl = rd(dwc, DWC3_DCTL);
    if (ctl & (1u << 31))
        io_write(NULL, DWC3_DCTL, ctl & ~(1u << 31));
    for (unsigned n = 0; n < 20000; n++) {
        if (rd(dwc, DWC3_DSTS) & (1u << 22))
            return !(rd(dwc, DWC3_DCTL) & (1u << 31));
        for (unsigned i = 0; i < rings; ++i) {
            unsigned reg = 0xc40c + 16*i;
            uint32_t pending = rd(dwc, reg) & 0xfffc;
            if (pending)
                io_write(NULL, reg, pending);
        }
        io_delay(NULL, 1);
    }
    return false;
}

static bool
usb_write_checked(unsigned reg, uint32_t value, uint32_t mask)
{
    *(volatile uint32_t *)(smmu + reg) = value;
    io_barrier(NULL);
    return ((rd(smmu, reg) ^ value) & mask) == 0;
}

static bool
usb_sync_bank(void)
{
    usb_write_checked(USB_CTX + 0x618, 0, 0);
    usb_write_checked(USB_CTX + 0x7f0, 1, 0);
    for (unsigned n = 0; n < 1000; n++) {
        if (!(rd(smmu, USB_CTX + 0x7f4) & 1))
            return true;
        io_delay(NULL, 1);
    }
    return false;
}

static bool
usb_bank_free(void)
{
    if (rd(smmu, 0x20) != 0x4c017e4c || rd(smmu, 0x24) != 0x5000002d ||
        (rd(smmu, 0) & 9) || rd(smmu, 0x48) || rd(smmu, 0x818) != 0x80000740 ||
        rd(smmu, USB_ROUTE) != 4 || (rd(smmu, USB_CTX + 0x58) & ~USB_FSR_IDLE) ||
        rd(smmu, usb_regs[0]) || rd(smmu, usb_regs[1]) || (rd(smmu, USB_CTX) & 1))
        return false;
    for (unsigned i = 0; i < 76; ++i) {
        uint32_t route = rd(smmu, 0xc00 + i * 4), smr = rd(smmu, 0x800 + i * 4);
        if ((route & 0x300ff) == USB_CB)
            return false;
        if (i != 6 && (smr >> 31) && !((smr ^ USB_SID) & 0x7fff & ~(smr >> 16)))
            return false;
    }
    return true;
}

static void
usb_restore_mapping(void)
{
    if (!usb_changed)
        return;
    if (rd(smmu, 0x818) != 0x80000740)
        return;
    if (rd(smmu, USB_ROUTE) == USB_CB && !usb_write_checked(USB_ROUTE, 4, ~0u))
        return;
    if (rd(smmu, USB_ROUTE) != 4)
        return;
    if (usb_changed == 11 && (!usb_write_checked(USB_CTX, 0, 1) || !usb_sync_bank()))
        return;
    while (usb_changed) {
        unsigned i = --usb_changed;
        if (!usb_write_checked(usb_regs[i], usb_saved[i], ~0u))
            say("mi8usb: CB41 restore mismatch reg=%#x\n", usb_regs[i]);
    }
}

static bool
usb_map_pages(void)
{
    uint64_t pa[3];
    mi8_usb_stage = -60;
    if (usb_changed || !usb_bank_free())
        return false;
    mi8_usb_stage = -61;
    if (!usb_finish_handoff())
        return false;
    mi8_usb_stage = -62;
    memset(usb_pt, 0, sizeof(usb_pt));
    for (unsigned i = 0; i < 3; ++i) {
        pa[i] = kvtophys((vm_offset_t)usb_pt[i]);
        if (!pa[i] || (pa[i] & 4095) || pa[i] >> 36)
            return false;
    }
    usb_pt[0][USB_IOVA >> 30] = pa[1] | 3;
    usb_pt[1][0] = pa[2] | 3;
    for (unsigned i = 0; i < DWC3_DMA_BYTES / 4096; ++i) {
        uint64_t page = kvtophys((vm_offset_t)&usb_dma[4096*i]);
        if (!page || (page & 4095) || page >> 36)
            return false;
        usb_pt[2][i] = page | 0xe43;
    }
    io_sync(NULL, usb_pt, sizeof(usb_pt), DWC3_TO_DEVICE);
    const uint32_t values[] = {
        0x1f300, 1, (uint32_t)pa[0], (uint32_t)(pa[0] >> 32) | USB_CB << 16,
        0x38011, 0x803519, 0, 0, 0xf404ff44, 0, 0x1127
    };
    const uint32_t masks[] = {
        0xff03f3ff, 1, ~0u, ~0u, 0x3801f, 0xffffffbf, ~0u, ~0u, ~0u, ~0u, 0x7ff
    };
    mi8_usb_stage = -63;
    for (unsigned i = 0; i < 11; i++)
        usb_saved[i] = rd(smmu, usb_regs[i]);
    if (!usb_bank_free())
        return false;
    for (unsigned i = 0; i < 11; i++) {
        /* Flush stale translations before enabling SCTLR.M, like camera TPG. */
        if (i == 10 && !usb_sync_bank()) {
            mi8_usb_stage = -81;
            goto fail;
        }
        mi8_usb_stage = -70 - (int)i;
        usb_changed = i + 1;
        if (!usb_write_checked(usb_regs[i], values[i], masks[i]))
            goto fail;
    }
    mi8_usb_stage = -83;
    if (rd(smmu, USB_CTX + 0x58) & ~USB_FSR_IDLE)
        goto fail;
    mi8_usb_stage = -84;
    if (rd(smmu, 0x48))
        goto fail;
    mi8_usb_stage = -82;
    if (rd(smmu, 0x818) != 0x80000740 || rd(smmu, USB_ROUTE) != 4 ||
        !usb_write_checked(USB_ROUTE, USB_CB, ~0u))
        goto fail;
    usb_dma_pa = USB_IOVA;
    return true;
fail:
    usb_restore_mapping();
    return false;
}
