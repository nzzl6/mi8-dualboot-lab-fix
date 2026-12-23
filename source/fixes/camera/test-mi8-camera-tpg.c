/*
 * Host-side fault and bounds tests for mi8_camera_tpg.c.inc.
 *
 * This model is deliberately not a hardware proof: it checks register
 * ordering, descriptor bounds, route ownership, rollback and page-table
 * translation with a software DMA model.  Only a RAM build can establish
 * that the real CSID/IFE/SMMU accept the sequence.
 */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { \
	fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); \
} } while (0)

typedef uintptr_t vm_offset_t;
typedef size_t vm_size_t;
typedef int kern_return_t;
#define KERN_SUCCESS 0
#define PAGE_SIZE 16384ul
#define PAGE_MASK (PAGE_SIZE - 1)
#define round_page(x) (((x) + PAGE_MASK) & ~PAGE_MASK)
#define KMA_DATA 1
#define KMA_KOBJECT 2
#define KMA_ZERO 4
#define KMA_PERMANENT 8
#define VM_KERN_MEMORY_IOKIT 7
#define VM_WIMG_IO 1
#define NSEC_PER_USEC 1000
#define MI8_CAMERA_HOST_TEST 1
#define __unused __attribute__((unused))

static char kernel_map_storage;
#define kernel_map (&kernel_map_storage)

struct host_lock { bool held; };
static struct host_lock wsmmu_lock;

#define SMMUB 0x15000000u
#define GCCB  0x0010b000u
#define CAMCCB 0x0ad00000u
#define VFEB  0x0acaf000u
#define CSIDB 0x0acb3000u
#define CB_BASE 0x40000u
#define CELLS 4096
#define BLOCKS 64
#define MAPS 32
#define LOGSZ 65536

struct cell { uintptr_t at; uint32_t v; };
static struct cell cells[CELLS], snap[CELLS];
static unsigned ncells, nsnap;
struct block { vm_offset_t va; uint64_t pa; size_t size; bool live; };
static struct block blocks[BLOCKS];
static unsigned nblocks;
static uint64_t nextpa = 0x200000000ull;
struct hmap { vm_offset_t pa; size_t size; bool live; };
static struct hmap maps[MAPS];
static unsigned nmaps;
static char logbuf[LOGSZ];
static size_t loglen;
static uint64_t sim_us;
static unsigned writes_smmu, writes_gcc, writes_camcc, writes_vfe, writes_csid;
static unsigned host_dma_bytes;
static bool host_dma_done;

static uintptr_t reject_addr;
static unsigned reject_left;
static bool sticky_cbar;
static bool s2cr_sticky;
static bool tlb_sync_timeout;
static uint32_t rcg_stuck;
static uint32_t branch_stuck;
static bool vfe_reset_no_ack;
static bool csid_reset_no_ack;
static bool wm_update_no_ack;
static bool no_frame_done;
static bool dma_fault;

static uint32_t rd(vm_offset_t);
static void wr(vm_offset_t, uint32_t);
static void settle(void);
static void delay(unsigned);
static void delay_for_interval(unsigned, unsigned);
static int say(const char *, ...);
static kern_return_t kmem_alloc(void *, vm_offset_t *, size_t, int, int);
static void kmem_free(void *, vm_offset_t, size_t);
static vm_offset_t ml_io_map_unmappable(vm_offset_t, vm_size_t, unsigned);
static void ml_io_unmap(vm_offset_t, vm_size_t);
static uint64_t kvtophys(vm_offset_t);
static void lck_mtx_lock(struct host_lock *);
static void lck_mtx_unlock(struct host_lock *);

static uint32_t *cell_ref(uintptr_t a)
{
	for (unsigned i = 0; i < ncells; i++) if (cells[i].at == a) return &cells[i].v;
	CHECK(ncells < CELLS);
	cells[ncells].at = a;
	cells[ncells].v = 0;
	return &cells[ncells++].v;
}

static bool cell_lookup(uintptr_t a, uint32_t *v)
{
	for (unsigned i = 0; i < ncells; i++) if (cells[i].at == a) { *v = cells[i].v; return true; }
	return false;
}

#include "mi8_camera_tpg.c.inc"

static uint8_t
pattern(unsigned i)
{
	unsigned x = i % MI8_TPG_W, y = i / MI8_TPG_W;
	return (uint8_t)(0x10 + (x / 80) * 0x11 + (y & 7));
}

static void
log_clear(void)
{
	loglen = 0;
	logbuf[0] = 0;
}

static int
say(const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(logbuf + loglen, sizeof(logbuf) - loglen, fmt, ap);
	va_end(ap);
	if (n > 0) {
		size_t add = (size_t)n;
		if (add >= sizeof(logbuf) - loglen) add = sizeof(logbuf) - loglen - 1;
		loglen += add;
	}
	return n;
}

static bool
logged(const char *needle)
{
	return strstr(logbuf, needle) != NULL;
}

static void settle(void) { __asm__ volatile ("" ::: "memory"); }
static void delay(unsigned us) { sim_us += us; }
static void delay_for_interval(unsigned n, unsigned scale) { sim_us += (uint64_t)n * scale / 1000; }

static void *
host_pa_ptr(uint64_t pa, size_t len)
{
	for (unsigned i = 0; i < nblocks; i++) {
		if (blocks[i].live && pa >= blocks[i].pa && pa + len <= blocks[i].pa + blocks[i].size) {
			return (void *)(blocks[i].va + (pa - blocks[i].pa));
		}
	}
	return NULL;
}

static kern_return_t
kmem_alloc(void *map __unused, vm_offset_t *out, size_t size, int flags, int tag __unused)
{
	void *p = NULL;
	if (nblocks == BLOCKS || posix_memalign(&p, PAGE_SIZE, size) != 0) return ENOMEM;
	if (flags & KMA_ZERO) memset(p, 0, size);
	blocks[nblocks].va = (vm_offset_t)p;
	blocks[nblocks].pa = nextpa;
	blocks[nblocks].size = size;
	blocks[nblocks].live = true;
	*out = (vm_offset_t)p;
	nextpa += ((size + PAGE_MASK) & ~PAGE_MASK) + 0x10000;
	nblocks++;
	return KERN_SUCCESS;
}

static void
kmem_free(void *map __unused, vm_offset_t va, size_t size)
{
	for (unsigned i = 0; i < nblocks; i++) {
		if (blocks[i].live && blocks[i].va == va) {
			CHECK(blocks[i].size == size);
			free((void *)va);
			blocks[i].live = false;
			return;
		}
	}
	CHECK(false && "kmem_free of unknown block");
}

static vm_offset_t
ml_io_map_unmappable(vm_offset_t pa, vm_size_t size, unsigned flags __unused)
{
	CHECK(nmaps < MAPS);
	maps[nmaps++] = (struct hmap){ pa, size, true };
	return pa;
}

static void
ml_io_unmap(vm_offset_t pa, vm_size_t size)
{
	for (unsigned i = 0; i < nmaps; i++) {
		if (maps[i].live && maps[i].pa == pa && maps[i].size == size) {
			maps[i].live = false;
			return;
		}
	}
	CHECK(false && "unmap of unknown mapping");
}

static uint64_t
kvtophys(vm_offset_t va)
{
	for (unsigned i = 0; i < nblocks; i++) {
		if (blocks[i].live && va >= blocks[i].va && va < blocks[i].va + blocks[i].size) {
			return blocks[i].pa + (va - blocks[i].va);
		}
	}
	return 0;
}

static void lck_mtx_lock(struct host_lock *l) { CHECK(!l->held); l->held = true; }
static void lck_mtx_unlock(struct host_lock *l) { CHECK(l->held); l->held = false; }

static unsigned
smmu_bank(void)
{
	uint32_t raw = *cell_ref(SMMUB + MI8_TPG_SMMU_S2CR(0));
	(void)raw;
	for (unsigned n = 0; n < 76; n++) {
		uint32_t smr = *cell_ref(SMMUB + MI8_TPG_SMMU_SMR(n));
		if (!(smr & 0x80000000u)) continue;
		uint32_t mask = (smr >> 16) & 0x7fffu;
		if ((((smr & 0x7fffu) ^ 0x808u) & ~mask) != 0) continue;
		uint32_t s2cr = *cell_ref(SMMUB + MI8_TPG_SMMU_S2CR(n));
		if (((s2cr >> 16) & 3u) == 0 && (s2cr & 0xffu) < 45) return s2cr & 0xffu;
	}
	return 0xffu;
}

static bool
translate(uint32_t iova, uint64_t *out)
{
	unsigned bank = smmu_bank();
	if (bank == 0xffu) return false;
	uint32_t cb = CB_BASE + bank * MI8_TPG_SMMU_PAGES;
	if (!(*cell_ref(SMMUB + cb) & 1u) || !(*cell_ref(SMMUB + MI8_TPG_SMMU_CBAR(bank)) & (1u << 16))) return false;
	if (!(*cell_ref(SMMUB + MI8_TPG_SMMU_CBA2R(bank)) & 1u)) return false;
	uint32_t lo = *cell_ref(SMMUB + cb + MI8_TPG_CB_TTBR0);
	uint32_t hi = *cell_ref(SMMUB + cb + MI8_TPG_CB_TTBR0 + 4);
	uint64_t table = ((uint64_t)(hi & 0xffffu) << 32) | (lo & 0x0000fffffffff000ull);
	unsigned shifts[2] = { 30, 21 };
	for (unsigned level = 0; level < 2; level++) {
		uint64_t *l = (uint64_t *)host_pa_ptr(table, PAGE_SIZE);
		if (!l) return false;
		uint64_t e = l[(iova >> shifts[level]) & 511u];
		if ((e & 3u) != 3u) return false;
		table = e & 0x0000fffffffff000ull;
	}
	uint64_t *l3 = (uint64_t *)host_pa_ptr(table, PAGE_SIZE);
	if (!l3) return false;
	uint64_t e = l3[(iova >> 12) & 511u];
	if ((e & 3u) != 3u || (e & 0x0000fffffffff000ull) == 0) return false;
	*out = (e & 0x0000fffffffff000ull) | (iova & 0xfffu);
	return true;
}

static void
start_dma(void)
{
	unsigned frame0 = *cell_ref(VFEB + MI8_TPG_VFE_WM(0x14));
	if (!no_frame_done) {
		if (dma_fault) {
			unsigned bank = smmu_bank();
			CHECK(bank < 45);
			uint32_t cb = CB_BASE + bank * MI8_TPG_SMMU_PAGES;
			*cell_ref(SMMUB + cb + MI8_TPG_CB_FSR) |= 2u;
			*cell_ref(SMMUB + cb + MI8_TPG_CB_FAR) = 0x40012345u;
			*cell_ref(SMMUB + cb + MI8_TPG_CB_FAR + 4) = 0;
		} else {
			for (unsigned slot = 0; slot < 2; slot++) {
				for (unsigned off = 0; off < MI8_TPG_FRAME; off += 4096) {
					uint64_t pa;
					CHECK(translate(frame0 + slot * MI8_TPG_FRAME + off, &pa));
					void *p = host_pa_ptr(pa, 4096);
					CHECK(p != NULL);
					uint8_t *b = (uint8_t *)p;
					for (unsigned k = 0; k < 4096; k++) {
						b[k] = pattern(off + k);
					}
					host_dma_bytes += 4096;
				}
			}
		}
		*cell_ref(VFEB + MI8_TPG_VFE_BUS_STATUS(1)) |= 1u;
		host_dma_done = true;
	}
}

static bool
is_branch(uint32_t off)
{
	for (unsigned i = 0; i < sizeof(mi8_tpg_branches) / sizeof(mi8_tpg_branches[0]); i++) {
		if (off == mi8_tpg_branches[i].cbcr) return true;
	}
	return false;
}

static bool
is_rcg(uint32_t off)
{
	for (unsigned i = 0; i < sizeof(mi8_tpg_rcgs) / sizeof(mi8_tpg_rcgs[0]); i++) {
		if (off == mi8_tpg_rcgs[i].cmd) return true;
	}
	return false;
}

static bool
reject(vm_offset_t at)
{
	if (reject_left && reject_addr == (uintptr_t)at) {
		reject_left--;
		return true;
	}
	return false;
}

static void
smmu_wr(uint32_t off, uint32_t v)
{
	writes_smmu++;
	if (reject(SMMUB + off)) return;
	if (off >= CB_BASE) {
		uint32_t page = off & ~0xfffu, reg = off & 0xfffu;
		if (reg == MI8_TPG_CB_TLBSYNC) {
			if (tlb_sync_timeout) *cell_ref(SMMUB + page + MI8_TPG_CB_TLBSTATUS) = 1;
			else *cell_ref(SMMUB + page + MI8_TPG_CB_TLBSTATUS) = 0;
			return;
		}
		if (reg == MI8_TPG_CB_TLBIALL) return;
		if (reg == MI8_TPG_CB_FSR) {
			uint32_t *p = cell_ref(SMMUB + off);
			*p &= ~v;
			return;
		}
		*cell_ref(SMMUB + off) = v;
		return;
	}
	if (off >= MI8_TPG_SMMU_S2CR(0) && off < MI8_TPG_SMMU_CBAR(0) &&
	    ((v >> 16) & 3u) == 2u && s2cr_sticky) return;
	if (off >= MI8_TPG_SMMU_CBAR(0) && off < MI8_TPG_SMMU_CBA2R(0) && v == 0 && sticky_cbar) return;
	*cell_ref(SMMUB + off) = v;
}

static void
gcc_wr(uint32_t off, uint32_t v)
{
	writes_gcc++;
	if (off == MI8_TPG_GCC_XO || off == MI8_TPG_GCC_AXI) {
		*cell_ref(GCCB + off) = (v & 1u) ? (v & ~MI8_TPG_CBCR_OFF) : (v | MI8_TPG_CBCR_OFF);
		return;
	}
	*cell_ref(GCCB + off) = v;
}

static void
camcc_wr(uint32_t off, uint32_t v)
{
	writes_camcc++;
	if (off == MI8_TPG_TITAN_GDSCR || off == MI8_TPG_IFE0_GDSCR) {
		*cell_ref(CAMCCB + off) = (v & MI8_TPG_GDSC_COLLAPSE) ? (v & ~MI8_TPG_GDSC_PWR_ON) : (v | MI8_TPG_GDSC_PWR_ON);
		return;
	}
	if (is_rcg(off)) {
		uint32_t nv = v & ~MI8_TPG_RCG_UPDATE;
		if ((v & MI8_TPG_RCG_UPDATE) && rcg_stuck == off) nv |= MI8_TPG_RCG_UPDATE;
		nv = (v & MI8_TPG_RCG_ROOT_EN) ? (nv & ~MI8_TPG_RCG_ROOT_OFF) : (nv | MI8_TPG_RCG_ROOT_OFF);
		*cell_ref(CAMCCB + off) = nv;
		return;
	}
	if (is_branch(off)) {
		uint32_t nv = (v & MI8_TPG_CBCR_ENABLE) ? (v & ~MI8_TPG_CBCR_OFF) : (v | MI8_TPG_CBCR_OFF);
		if ((v & MI8_TPG_CBCR_ENABLE) && branch_stuck == off) nv = (v & ~MI8_TPG_CBCR_ENABLE) | MI8_TPG_CBCR_OFF;
		*cell_ref(CAMCCB + off) = nv;
		return;
	}
	*cell_ref(CAMCCB + off) = v;
}

static void
vfe_wr(uint32_t off, uint32_t v)
{
	writes_vfe++;
	if (off == MI8_TPG_VFE_RESET_CMD) {
		if (!vfe_reset_no_ack) *cell_ref(VFEB + MI8_TPG_VFE_IRQ_STATUS0) |= 1u << 31;
		return;
	}
	if (off == MI8_TPG_VFE_IRQ_CLEAR0) { *cell_ref(VFEB + MI8_TPG_VFE_IRQ_STATUS0) &= ~v; return; }
	if (off == MI8_TPG_VFE_IRQ_CLEAR1) { *cell_ref(VFEB + MI8_TPG_VFE_IRQ_STATUS1) &= ~v; return; }
	if (off == MI8_TPG_VFE_REG_UPDATE) {
		if ((v & 2u) && !wm_update_no_ack) *cell_ref(VFEB + MI8_TPG_VFE_IRQ_STATUS0) |= 1u << 5;
		return;
	}
	if (off == MI8_TPG_VFE_IRQ_CMD || off == MI8_TPG_VFE_BUS_CLEAR_ALL ||
	    (off >= MI8_TPG_VFE_BUS_CLEAR(0) && off < MI8_TPG_VFE_BUS_STATUS(0))) {
		if (off >= MI8_TPG_VFE_BUS_CLEAR(0) && off < MI8_TPG_VFE_BUS_CLEAR(0) + 12)
			*cell_ref(VFEB + off) &= ~v;
		return;
	}
	*cell_ref(VFEB + off) = v;
}

static void
csid_wr(uint32_t off, uint32_t v)
{
	writes_csid++;
	if (off == MI8_TPG_CSID_TOP_CLEAR) { *cell_ref(CSIDB + MI8_TPG_CSID_TOP_STATUS) &= ~v; return; }
	if (off == MI8_TPG_CSID_IRQ_CMD) return;
	if (off == MI8_TPG_CSID_RST_STROBES) {
		if (!csid_reset_no_ack) *cell_ref(CSIDB + MI8_TPG_CSID_TOP_STATUS) |= 1u;
		return;
	}
	if (off == MI8_TPG_CSID_RX_CLEAR || off == MI8_TPG_CSID_RDI_CLEAR) return;
	*cell_ref(CSIDB + off) = v;
	if (off == MI8_TPG_CSID_TPG(0x00) && (v & 7u) == 7u) start_dma();
}

static uint32_t
rd(vm_offset_t at)
{
	if (at >= SMMUB && at < SMMUB + MI8_TPG_SMMU_MAP_BYTES) return *cell_ref(at);
	return *cell_ref(at);
}

static void
wr(vm_offset_t at, uint32_t v)
{
	if (at >= SMMUB && at < SMMUB + MI8_TPG_SMMU_MAP_BYTES) { smmu_wr((uint32_t)(at - SMMUB), v); return; }
	if (at >= GCCB && at < GCCB + 0x1000) { gcc_wr((uint32_t)(at - GCCB), v); return; }
	if (at >= CAMCCB && at < CAMCCB + MI8_TPG_CAMCC_SIZE) { camcc_wr((uint32_t)(at - CAMCCB), v); return; }
	if (at >= VFEB && at < VFEB + MI8_TPG_VFE_SIZE) { vfe_wr((uint32_t)(at - VFEB), v); return; }
	if (at >= CSIDB && at < CSIDB + MI8_TPG_CSID_SIZE) { csid_wr((uint32_t)(at - CSIDB), v); return; }
	*cell_ref(at) = v;
}

static void
free_all_blocks(void)
{
	for (unsigned i = 0; i < nblocks; i++) {
		if (blocks[i].live) free((void *)blocks[i].va);
	}
	memset(blocks, 0, sizeof(blocks));
	nblocks = 0;
}

static void
reset_model(void)
{
	free_all_blocks();
	memset(cells, 0, sizeof(cells));
	memset(snap, 0, sizeof(snap));
	memset(maps, 0, sizeof(maps));
	ncells = nsnap = nmaps = 0;
	nextpa = 0x200000000ull;
	sim_us = 0;
	writes_smmu = writes_gcc = writes_camcc = writes_vfe = writes_csid = 0;
	host_dma_bytes = 0;
	host_dma_done = false;
	reject_addr = 0;
	reject_left = 0;
	sticky_cbar = false;
	s2cr_sticky = false;
	tlb_sync_timeout = false;
	rcg_stuck = branch_stuck = 0;
	vfe_reset_no_ack = csid_reset_no_ack = wm_update_no_ack = false;
	no_frame_done = dma_fault = false;
	log_clear();

	#define C(a, v) (*cell_ref(a) = (v))
	C(SMMUB + MI8_TPG_SMMU_SCR0, 0x270406u);
	C(SMMUB + MI8_TPG_SMMU_IDR0, 0x4c017e4cu);
	C(SMMUB + MI8_TPG_SMMU_IDR1, 0x5000002du);
	static const uint32_t smr[] = {
		0x80080880u, 0x80080c80u, 0x800f00a0u, 0x800f00c0u, 0x800f00e0u,
		0x800f0100u, 0x80000740u, 0x80000760u, 0x80001821u, 0x80000040u,
	};
	static const unsigned s2cr[] = { 0, 0, 1, 1, 2, 2, 4, 4, 43, 44 };
	for (unsigned n = 0; n < 76; n++) {
		C(SMMUB + MI8_TPG_SMMU_SMR(n), n < 10 ? smr[n] : 0);
		C(SMMUB + MI8_TPG_SMMU_S2CR(n), n < 10 ? s2cr[n] : 0x200ffu);
	}
	for (unsigned b = 0; b < 45; b++) {
		C(SMMUB + MI8_TPG_SMMU_CBAR(b), 0);
		C(SMMUB + MI8_TPG_SMMU_CBA2R(b), 0);
		for (unsigned r = 0; r <= 0x68; r += 4) {
			if (r == 0 || r == 0x10 || r == 0x20 || r == 0x24 || r == 0x28 || r == 0x2c ||
			    r == 0x30 || r == 0x38 || r == 0x3c || r == 0x58 || r == 0x60 || r == 0x64 ||
			    r == 0x68 || r == 0x7f4) {
				C(SMMUB + CB_BASE + b * 0x1000 + r, 0);
			}
		}
	}
	for (unsigned b = 0; b <= 4; b++) {
		C(SMMUB + MI8_TPG_SMMU_CBAR(b), b == 0 ? 0x10003u : b == 4 ? 0x1f000u : 0x10000u);
		C(SMMUB + MI8_TPG_SMMU_CBA2R(b), 1);
		C(SMMUB + CB_BASE + b * 0x1000, 0xe0u);
		C(SMMUB + CB_BASE + b * 0x1000 + MI8_TPG_CB_FSR, 0x400u);
	}
	C(SMMUB + CB_BASE + 42 * 0x1000 + MI8_TPG_CB_FSR, 0x400u);
	C(SMMUB + MI8_TPG_SMMU_GFSR, 0);

	C(GCCB + MI8_TPG_GCC_AHB, 1);
	C(GCCB + MI8_TPG_GCC_XO, 0x80000000u);
	C(GCCB + MI8_TPG_GCC_AXI, 0x80000000u);
	C(CAMCCB + MI8_TPG_TITAN_GDSCR, 1);
	C(CAMCCB + MI8_TPG_IFE0_GDSCR, 1);
	for (unsigned i = 0; i < MI8_TPG_NRCG; i++) {
		C(CAMCCB + mi8_tpg_rcgs[i].cmd, 0x80000000u | ((i + 1u) << 8));
		C(CAMCCB + mi8_tpg_rcgs[i].cmd + 4, 0x1200u + i);
	}
	for (unsigned i = 0; i < MI8_TPG_NBR; i++) {
		C(CAMCCB + mi8_tpg_branches[i].cbcr,
		    i == 1 ? (1u | ((i + 1u) << 8)) : (0x80000000u | ((i + 1u) << 8)));
	}
	#undef C
	CHECK(ncells < CELLS);
}

static void
take_snapshot(void)
{
	memcpy(snap, cells, sizeof(snap));
	nsnap = ncells;
}

static void
restored(bool sticky_ok)
{
	for (unsigned i = 0; i < nsnap; i++) {
		uintptr_t a = snap[i].at;
		uint32_t now;
		if ((a >= VFEB && a < VFEB + MI8_TPG_VFE_SIZE) ||
		    (a >= CSIDB && a < CSIDB + MI8_TPG_CSID_SIZE)) continue;
		if (a >= SMMUB + CB_BASE && a < SMMUB + MI8_TPG_SMMU_MAP_BYTES) {
			uint32_t reg = (uint32_t)(a - SMMUB - CB_BASE) & 0xfffu;
			/* FAR/FSYNR0 are read-only evidence left by a cleared fault. */
			if (reg == MI8_TPG_CB_FAR || reg == MI8_TPG_CB_FAR + 4 ||
			    reg == MI8_TPG_CB_FSYNR0) continue;
		}
		if (!cell_lookup(a, &now)) now = 0;
		if (sticky_ok && a == SMMUB + MI8_TPG_SMMU_CBAR(42)) continue;
		if (sticky_ok && a >= SMMUB + MI8_TPG_SMMU_S2CR(70) &&
		    a <= SMMUB + MI8_TPG_SMMU_S2CR(75) && now == 42u) continue;
		if (now != snap[i].v) {
			fprintf(stderr, "restore mismatch at %#lx: before %#x after %#x\n",
			    (unsigned long)a, snap[i].v, now);
		}
		CHECK(now == snap[i].v);
	}
	CHECK(nmaps == 0 || !maps[0].live);
	for (unsigned i = 0; i < nmaps; i++) CHECK(!maps[i].live);
}

static void
no_blocks(void)
{
	for (unsigned i = 0; i < nblocks; i++) CHECK(!blocks[i].live);
	CHECK(!wsmmu_lock.held);
}

static void
same_before_all(void)
{
	for (unsigned i = 0; i < nsnap; i++) {
		uint32_t now;
		CHECK(cell_lookup(snap[i].at, &now));
		CHECK(now == snap[i].v);
	}
}

static void
no_clock_writes(void)
{
	CHECK(writes_gcc == 0 && writes_camcc == 0 && writes_vfe == 0 && writes_csid == 0);
}

static uint32_t
expected_fnv(const uint8_t *data, size_t n)
{
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < n; i++) h = (h ^ data[i]) * 16777619u;
	return h;
}

static void
scenario_success(bool sticky, bool s2cr_locked)
{
	reset_model();
	sticky_cbar = sticky;
	s2cr_sticky = s2cr_locked;
	take_snapshot();
	int e = mi8_tpg_capture();
	CHECK(e == 0);
	CHECK(host_dma_done && host_dma_bytes == 2 * MI8_TPG_FRAME);
	CHECK(mi8_tpg_last_summary.frame_done && mi8_tpg_last_summary.wrote_data);
	CHECK(mi8_tpg_last_summary.changed[0] == MI8_TPG_FRAME);
	CHECK(mi8_tpg_last_summary.changed[1] == MI8_TPG_FRAME);
	CHECK(mi8_tpg_last_summary.changed[2] == 0 && mi8_tpg_last_summary.changed[3] == 0);
	uint8_t frame[MI8_TPG_FRAME];
	for (unsigned i = 0; i < MI8_TPG_FRAME; i++) frame[i] = pattern(i);
	uint32_t h = expected_fnv(frame, sizeof(frame));
	CHECK(mi8_tpg_last_summary.fnv[0] == h && mi8_tpg_last_summary.fnv[1] == h);
	CHECK(logged("tpg WM0 BUF_DONE") && logged("tpg smmu cleanup bank=42 routes_inert=yes"));
	CHECK((sticky || s2cr_locked) ? logged("exact_restore=no") : logged("exact_restore=yes"));
	if (s2cr_locked) CHECK(logged("S2CR75 restore read 0x2a old 0x200ff"));
	CHECK(logged("tpg clock restore=yes"));
	CHECK(sim_us >= 5000);
	restored(sticky);
	no_blocks();
	printf("PASS success%s%s\n", sticky ? " (sticky CBAR accepted as inert)" : "",
	    s2cr_locked ? " (sticky S2CR FAULT restore accepted as inert)" : "");
}

static void
scenario_no_writes(const char *name, void (*setup)(void))
{
	reset_model();
	setup();
	take_snapshot();
	int e = mi8_tpg_capture();
	CHECK(e != 0);
	CHECK(writes_vfe == 0 && writes_csid == 0);
	no_clock_writes();
	same_before_all();
	no_blocks();
	printf("PASS rejected before hardware: %s\n", name);
}

static void bad_scr(void) { *cell_ref(SMMUB + MI8_TPG_SMMU_SCR0) = 0x270407u; }
static void conflict(void) { *cell_ref(SMMUB + MI8_TPG_SMMU_SMR(60)) = 0x80000808u; }
static void no_smr(void)
{
	for (unsigned n = 10; n < 71; n++) *cell_ref(SMMUB + MI8_TPG_SMMU_SMR(n)) = 0x80000400u + n;
}
static void no_bank(void)
{
	for (unsigned b = 0; b < 43; b++) *cell_ref(SMMUB + MI8_TPG_SMMU_CBAR(b)) = 0x10000u;
}
static void ahb_off(void) { *cell_ref(GCCB + MI8_TPG_GCC_AHB) = 0x80000001u; }

static void
scenario_write_fail(void)
{
	reset_model();
	reject_addr = SMMUB + MI8_TPG_SMMU_CBAR(42);
	reject_left = 1;
	take_snapshot();
	int e = mi8_tpg_capture();
	CHECK(e != 0);
	no_clock_writes();
	restored(false);
	no_blocks();
	printf("PASS CBAR readback failure rolls back without camera block writes\n");
}

static void
scenario_route_fail(void)
{
	reset_model();
	reject_addr = SMMUB + MI8_TPG_SMMU_SMR(72);
	reject_left = 1;
	take_snapshot();
	int e = mi8_tpg_capture();
	CHECK(e != 0);
	no_clock_writes();
	restored(false);
	no_blocks();
	printf("PASS partial SMMU route install is revoked before clock work\n");
}

static void
scenario_clock_fail(void)
{
	reset_model();
	rcg_stuck = 0x6054;
	take_snapshot();
	int e = mi8_tpg_capture();
	CHECK(e != 0);
	CHECK(writes_vfe == 0 && writes_csid == 0);
	restored(false);
	no_blocks();
	printf("PASS RCG timeout restores clocks and SMMU\n");

	reset_model();
	branch_stuck = 0xb124;
	take_snapshot();
	e = mi8_tpg_capture();
	CHECK(e != 0);
	CHECK(writes_vfe == 0 && writes_csid == 0);
	restored(false);
	no_blocks();
	printf("PASS branch timeout restores earlier branches, clocks and SMMU\n");
}

static void
scenario_block_fail(void)
{
	reset_model();
	vfe_reset_no_ack = true;
	take_snapshot();
	int e = mi8_tpg_capture();
	CHECK(e != 0 && !host_dma_done);
	restored(false);
	no_blocks();
	printf("PASS VFE reset timeout cleans up\n");

	reset_model();
	csid_reset_no_ack = true;
	take_snapshot();
	e = mi8_tpg_capture();
	CHECK(e != 0 && !host_dma_done);
	restored(false);
	no_blocks();
	printf("PASS CSID reset timeout cleans up\n");

	reset_model();
	wm_update_no_ack = true;
	take_snapshot();
	e = mi8_tpg_capture();
	CHECK(e == 0 && host_dma_done && mi8_tpg_last_summary.wrote_data);
	CHECK(logged("RDI0 update=NOT_ACKED"));
	restored(false);
	no_blocks();
	printf("PASS late/missing WM0 update ack is not failure when BUF_DONE arrives\n");
}

static void
scenario_timeout(void)
{
	reset_model();
	no_frame_done = true;
	take_snapshot();
	int e = mi8_tpg_capture();
	CHECK(e == ETIMEDOUT);
	CHECK(mi8_tpg_last_summary.frame_done == false);
	CHECK(!mi8_tpg_last_summary.wrote_data);
	CHECK(logged("tpg WM0 NO_BUF_DONE"));
	CHECK(sim_us > 2000000);
	restored(false);
	no_blocks();
	printf("PASS bounded frame timeout (%llu simulated us) restores everything\n",
	    (unsigned long long)sim_us);
}

static void
scenario_fault(void)
{
	reset_model();
	dma_fault = true;
	take_snapshot();
	int e = mi8_tpg_capture();
	CHECK(e == EIO);
	CHECK(host_dma_done);
	CHECK(logged("tpg SMMU fsr=0x402"));
	restored(false);
	no_blocks();
	printf("PASS SMMU fault is reported and cleaned up\n");
}

static void
scenario_tlb_timeout(void)
{
	reset_model();
	tlb_sync_timeout = true;
	take_snapshot();
	int e = mi8_tpg_capture();
	CHECK(e != 0);
	CHECK(logged("TLB sync timed out"));
	CHECK(writes_gcc == 0 && writes_camcc == 0 && writes_vfe == 0 && writes_csid == 0);
	CHECK(!mi8_tpg_last_summary.wrote_data);
	/* The model requires retained backing memory when translation is not
	 * confirmed inert.  At least the MMIO mapping and lock are released. */
	for (unsigned i = 0; i < nmaps; i++) CHECK(!maps[i].live);
	CHECK(!wsmmu_lock.held);
	printf("PASS TLB timeout retains backing memory and never starts camera blocks\n");
}

int
main(void)
{
	scenario_success(false, false);
	scenario_success(true, false);
	scenario_success(true, true);
	scenario_no_writes("bad SCR0", bad_scr);
	scenario_no_writes("pre-existing IFE stream match", conflict);
	scenario_no_writes("not enough free SMRs", no_smr);
	scenario_no_writes("no unclaimed context bank", no_bank);
	scenario_no_writes("GCC CAMERA_AHB off", ahb_off);
	scenario_write_fail();
	scenario_route_fail();
	scenario_clock_fail();
	scenario_block_fail();
	scenario_timeout();
	scenario_fault();
	scenario_tlb_timeout();
	free_all_blocks();
	printf("Camera TPG host model PASS\n");
	return 0;
}
