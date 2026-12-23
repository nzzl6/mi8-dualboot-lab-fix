#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define USB_SID 0x740u
#define DWC3_DMA_BYTES 32768
#define DWC3_TO_DEVICE 1
#define DWC3_DSTS 0xc70c
#define DWC3_DCTL 0xc704
typedef uintptr_t vm_offset_t;
static uint32_t regs[0x80000/4], core[0x10000/4];
static uintptr_t smmu = (uintptr_t)regs, dwc = (uintptr_t)core;
static uint64_t usb_dma_pa;
static _Alignas(16384) uint8_t usb_dma[DWC3_DMA_BYTES];
static uint32_t rd(uintptr_t base, unsigned off) { return *(uint32_t *)(base+off); }
static uint64_t kvtophys(uintptr_t a) { return 0x80000000u + (a & 0xfffffff); }
static bool reject;
static int mi8_usb_stage;
static void io_write(void *cookie, unsigned reg, uint32_t value)
{
    if (reg == 0xc40c) {
        core[reg/4] -= value;
        if (!core[reg/4]) core[DWC3_DSTS/4] |= 1u << 22;
    } else core[reg/4] = value;
}
static unsigned injected;
static void io_barrier(void *cookie) {
    if (reject) regs[0x69010/4] = 0;
    if (regs[0x69000/4] & 1) {
        regs[0x69058/4] = injected == 1 ? 0x402 : 0x400;
        if (injected == 2) regs[0x48/4] = 1;
    }
}
#define io_delay(a,b) ((void)0)
#define io_sync(a,b,c,d) ((void)0)
#define say printf
#include "dma.inc"

int main(void)
{
    regs[0x20/4] = 0x4c017e4c;
    regs[0x24/4] = 0x5000002d;
    regs[0x818/4] = 0x80000740;
    regs[USB_ROUTE/4] = 4;
    core[0xc144/4] = 1u << 15;
    core[0xc120/4] = 0x5533300a;
    assert(!usb_map_pages() && mi8_usb_stage == -61);
    core[DWC3_DCTL/4] = 1u << 31;
    core[0xc40c/4] = 8;
    assert(usb_finish_handoff() && !core[DWC3_DCTL/4] && !core[0xc40c/4]);
    regs[0xc00/4] = USB_CB;
    assert(!usb_map_pages());
    regs[0xc00/4] = 0;
    regs[0x800/4] = 0x80000740;
    assert(!usb_map_pages());
    regs[0x800/4] = 0;
    reject = true;
    assert(!usb_map_pages() && !usb_changed && regs[USB_ROUTE/4] == 4);
    reject = false;
    regs[(USB_CTX+0x7f4)/4] = 1;
    assert(!usb_map_pages() && mi8_usb_stage == -81 && !usb_changed);
    regs[(USB_CTX+0x7f4)/4] = 0;
    for (injected = 1; injected <= 2; ++injected) {
        assert(!usb_map_pages() && mi8_usb_stage == -82-(int)injected);
        assert(!usb_changed && regs[USB_ROUTE/4] == 4);
        regs[(USB_CTX+0x58)/4] = regs[0x48/4] = 0;
    }
    injected = 0;
    regs[(USB_CTX+0x58)/4] = USB_FSR_IDLE;
    puts("PASS timeout, context fault, global fault, idle bit");
    assert(usb_map_pages() && usb_dma_pa == USB_IOVA && regs[USB_ROUTE/4] == USB_CB);
    for (unsigned i = 0; i < 512; i++)
        assert(usb_pt[2][i] == (i < 8 ? (kvtophys((uintptr_t)&usb_dma[i*4096]) | 0xe43) : 0));
    usb_restore_mapping();
    assert(regs[USB_ROUTE/4] == 4 && usb_bank_free());
    for (unsigned i = 0; i < 11; i++) assert(!rd(smmu, usb_regs[i]));
    puts("PASS halt, busy bank, overlapping SID, failed readback, 8 PTEs, restore");
}
