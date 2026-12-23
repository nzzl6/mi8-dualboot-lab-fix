/*
 * Mi 8 camera IFE bring-up, stage 4: CSID0 test pattern -> RDI0 -> IFE0
 * write master 0 -> four RAW8 frame slots.  This file is folded into
 * bsd/dev/mi8_rproc.c and is dormant unless mi8_camera_stage=4 is requested.
 *
 * The power/identification stages remain in mi8_camera_probe.c.inc.  This
 * stage never touches a regulator, a sensor or the persistent boot image.
 * Register addresses and the TPG sequence come from Bergamota-fix's working
 * iOS 26 driver (reference 3076/3080b/3086); the SMMU bank allocation and
 * page-table attributes follow this tree's already device-tested apps-SMMU
 * and Wi-Fi helpers.  The write master only sees the exact pages of its
 * 1.2 MiB IOVA window, never a 2 MiB identity alias of neighbouring memory.
 */
#ifndef MI8_CAMERA_TPG_INCLUDED
#define MI8_CAMERA_TPG_INCLUDED

#define MI8_TPG_W                  640u
#define MI8_TPG_H                  480u
#define MI8_TPG_FRAME              (MI8_TPG_W * MI8_TPG_H)
#define MI8_TPG_SLOTS              4u
#define MI8_TPG_BYTES              (MI8_TPG_FRAME * MI8_TPG_SLOTS)
#define MI8_TPG_FILL               0xa5u
#define MI8_TPG_SIDS               6u

#define MI8_TPG_GCC_PA             0x0010b000ul
#define MI8_TPG_GCC_AHB            0x008u
#define MI8_TPG_GCC_AXI            0x020u
#define MI8_TPG_GCC_XO             0x02cu
#define MI8_TPG_CAMCC_PA           0x0ad00000ul
#define MI8_TPG_CAMCC_SIZE         0x10000ul
#define MI8_TPG_VFE_PA             0x0acaf000ul
#define MI8_TPG_VFE_SIZE           0x4000ul
#define MI8_TPG_CSID_PA            0x0acb3000ul
#define MI8_TPG_CSID_SIZE          0x1000ul
#define MI8_TPG_TITAN_GDSCR        0xb134u
#define MI8_TPG_IFE0_GDSCR         0x9004u
#define MI8_TPG_GDSC_COLLAPSE      0x1u
#define MI8_TPG_GDSC_PWR_ON        0x80000000u
#define MI8_TPG_CBCR_OFF           0x80000000u
#define MI8_TPG_CBCR_ENABLE        0x1u
#define MI8_TPG_RCG_UPDATE         0x1u
#define MI8_TPG_RCG_ROOT_EN        0x2u
#define MI8_TPG_RCG_ROOT_OFF       0x80000000u

#define MI8_TPG_VFE_RESET_CMD      0x018u
#define MI8_TPG_VFE_IRQ_CMD        0x058u
#define MI8_TPG_VFE_IRQ_MASK0      0x05cu
#define MI8_TPG_VFE_IRQ_MASK1      0x060u
#define MI8_TPG_VFE_IRQ_CLEAR0     0x064u
#define MI8_TPG_VFE_IRQ_CLEAR1     0x068u
#define MI8_TPG_VFE_IRQ_STATUS0    0x06cu
#define MI8_TPG_VFE_IRQ_STATUS1    0x070u
#define MI8_TPG_VFE_VIOLATION      0x07cu
#define MI8_TPG_VFE_REG_UPDATE     0x4acu
#define MI8_TPG_VFE_BUS_MASK(n)    (0x2044u + 4u * (n))
#define MI8_TPG_VFE_BUS_CLEAR(n)   (0x2050u + 4u * (n))
#define MI8_TPG_VFE_BUS_STATUS(n)  (0x205cu + 4u * (n))
#define MI8_TPG_VFE_BUS_CLEAR_ALL  0x2068u
#define MI8_TPG_VFE_WM(r)          (0x2200u + (r))

#define MI8_TPG_CSID_RST_STROBES   0x010u
#define MI8_TPG_CSID_RX_STATUS     0x020u
#define MI8_TPG_CSID_RX_MASK       0x024u
#define MI8_TPG_CSID_RX_CLEAR      0x028u
#define MI8_TPG_CSID_RDI_STATUS    0x040u
#define MI8_TPG_CSID_RDI_MASK      0x044u
#define MI8_TPG_CSID_RDI_CLEAR     0x048u
#define MI8_TPG_CSID_TOP_STATUS    0x070u
#define MI8_TPG_CSID_TOP_MASK      0x074u
#define MI8_TPG_CSID_TOP_CLEAR     0x078u
#define MI8_TPG_CSID_IRQ_CMD       0x080u
#define MI8_TPG_CSID_RX_CFG0       0x100u
#define MI8_TPG_CSID_RX_CFG1       0x104u
#define MI8_TPG_CSID_RDI(r)        (0x300u + (r))
#define MI8_TPG_CSID_TPG(r)        (0x600u + (r))

static const struct {
	const char *name;
	uint32_t cmd;
} mi8_tpg_rcgs[] = {
	{ "slow_ahb", 0x6054u },
	{ "cphy_rx", 0x9060u },
	{ "ife_0", 0x900cu },
	{ "ife_0_csid", 0x9038u },
};

static const struct {
	const char *name;
	uint32_t cbcr;
} mi8_tpg_branches[] = {
	{ "cpas_ahb", 0xb11cu },
	{ "soc_ahb", 0xb13cu },
	{ "camnoc_axi", 0xb124u },
	{ "ife_0_axi", 0x907cu },
	{ "ife_0", 0x9024u },
	{ "ife_0_csid", 0x9050u },
	{ "ife_0_cphy_rx", 0x9078u },
};

static const uint16_t mi8_tpg_streams[MI8_TPG_SIDS] = {
	0x808, 0x810, 0x818, 0xc08, 0xc10, 0xc18,
};

#define MI8_TPG_NRCG (sizeof(mi8_tpg_rcgs) / sizeof(mi8_tpg_rcgs[0]))
#define MI8_TPG_NBR  (sizeof(mi8_tpg_branches) / sizeof(mi8_tpg_branches[0]))

/* This tree maps the IFE's six streams into a private camera context. */
#define MI8_TPG_SMMU_PA            0x15000000ul
#define MI8_TPG_SMMU_MAP_BYTES     0x80000ul
#define MI8_TPG_SMMU_PAGES         0x1000u
#define MI8_TPG_SMMU_MAX_SMR       128u
#define MI8_TPG_SMMU_MAX_CB        128u
#define MI8_TPG_SMMU_SCR0          0x000u
#define MI8_TPG_SMMU_IDR0          0x020u
#define MI8_TPG_SMMU_IDR1          0x024u
#define MI8_TPG_SMMU_GFSR          0x048u
#define MI8_TPG_SMMU_SMR(n)        (0x800u + 4u * (n))
#define MI8_TPG_SMMU_S2CR(n)       (0xc00u + 4u * (n))
#define MI8_TPG_SMMU_CBAR(n)       (0x1000u + 4u * (n))
#define MI8_TPG_SMMU_CBA2R(n)      (0x1800u + 4u * (n))
#define MI8_TPG_SMMU_CB(n)         (0x40000u + MI8_TPG_SMMU_PAGES * (n))
#define MI8_TPG_CB_SCTLR           0x00u
#define MI8_TPG_CB_TCR2            0x10u
#define MI8_TPG_CB_TTBR0           0x20u
#define MI8_TPG_CB_TTBR1           0x28u
#define MI8_TPG_CB_TCR             0x30u
#define MI8_TPG_CB_MAIR0           0x38u
#define MI8_TPG_CB_MAIR1           0x3cu
#define MI8_TPG_CB_FSR             0x58u
#define MI8_TPG_CB_FAR             0x60u
#define MI8_TPG_CB_FSYNR0          0x68u
#define MI8_TPG_CB_TLBIALL         0x618u
#define MI8_TPG_CB_TLBSYNC         0x7f0u
#define MI8_TPG_CB_TLBSTATUS       0x7f4u

#define MI8_TPG_SMMU_CBAR_VALUE    ((1u << 16) | (3u << 8) | (15u << 12))
#define MI8_TPG_SMMU_CBAR_MASK     0xff03f3ffu
#define MI8_TPG_SMMU_TCR           (25u | (1u << 8) | (1u << 10) | (3u << 12) | (1u << 23))
#define MI8_TPG_SMMU_TCR_MASK      0xffffffbfu
#define MI8_TPG_SMMU_TCR2          (1u | (1u << 4) | (7u << 15))
#define MI8_TPG_SMMU_TCR2_MASK     0x3801fu
#define MI8_TPG_SMMU_MAIR0         0xf404ff44u
#define MI8_TPG_SMMU_SCTLR         ((1u << 0) | (1u << 1) | (1u << 2) | (1u << 5) | \
                                    (1u << 8) | (1u << 12))
#define MI8_TPG_SMMU_SCTLR_MASK    0x07ffu
#define MI8_TPG_SMMU_PTE           (3ull | (1ull << 6) | (2ull << 8) | \
                                    (1ull << 10) | (1ull << 11))
#define MI8_TPG_SMMU_PA_MASK       0x0000fffffffff000ull
#define MI8_TPG_SMMU_FSR_STD       0xc00001feu
#define MI8_TPG_SMMU_FSR_IDLE      0x00000400u
#define MI8_TPG_SMMU_32BIT_IOVA    0x40000000u
#define MI8_TPG_SMMU_MAX_TABLES    32u /* three guarded IMX363 12 MP RAW10 slots */
#define MI8_TPG_SMMU_L3_BYTES      (2u * 1024u * 1024u)
#define MI8_TPG_MAP_DOWN(pa)       ((pa) & ~(vm_offset_t)(PAGE_SIZE - 1))
#define MI8_TPG_MAP_SPAN(pa, size) ((((pa) & (PAGE_SIZE - 1)) + (size) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1))

struct mi8_tpg_fault {
	uint32_t fsr, gfsr, sgfsynr1;
	uint64_t far, gfar;
};

struct mi8_tpg_smmu {
	vm_offset_t base, tables;
	vm_size_t tables_size;
	unsigned table_pages;
	bool lock_held, mapped, tables_allocated, stopped;
	bool safe, restored, retained;
	uint32_t scr0, idr0, idr1, gfsr;
	unsigned nsmr, ncb, ns2cb;
	uint32_t cb_base;
	int bank;
	uint32_t cb_off;
	uint32_t slots[MI8_TPG_SIDS], old_smr[MI8_TPG_SIDS], old_s2cr[MI8_TPG_SIDS];
	bool slot_used[MI8_TPG_SIDS], s2cr_written[MI8_TPG_SIDS], smr_written[MI8_TPG_SIDS];
	unsigned sids_written;
	bool bank_written, sctlr_written;
	uint32_t old_cbar, old_cba2r, old_sctlr, old_tcr2;
	uint32_t old_ttbr0_lo, old_ttbr0_hi, old_ttbr1_lo, old_ttbr1_hi;
	uint32_t old_tcr, old_mair0, old_mair1, old_fsr;
	uint32_t table_root_pa, table_l2_pa, table_l3_pa;
};

struct mi8_tpg_hw {
	vm_offset_t gcc, camcc, vfe, csid;
	vm_offset_t gcc_map, camcc_map, vfe_map, csid_map;
	vm_size_t gcc_map_size, camcc_map_size, vfe_map_size, csid_map_size;
	bool gcc_mapped, camcc_mapped, vfe_mapped, csid_mapped;
	bool xo_owned, axi_owned, top_owned, ife_owned;
	uint32_t old_xo, old_axi, old_top, old_ife;
	uint32_t old_rcg_cmd[MI8_TPG_NRCG], old_rcg_cfg[MI8_TPG_NRCG];
	uint32_t old_branch[MI8_TPG_NBR];
	unsigned nrcg, nbr;
};

struct mi8_tpg_summary {
	uint32_t changed[MI8_TPG_SLOTS];
	uint32_t fnv[MI8_TPG_SLOTS];
	bool frame_done, wrote_data;
};

static struct mi8_tpg_summary mi8_tpg_last_summary;

static void
mi8_tpg_cache_sync(const void *va, size_t len)
{
#ifndef MI8_CAMERA_HOST_TEST
	uint64_t ctr;
	uintptr_t line, at, end;

	__asm__ volatile ("mrs %0, ctr_el0" : "=r"(ctr));
	line = (uintptr_t)4 << ((ctr >> 16) & 0xf);
	at = (uintptr_t)va & ~(line - 1);
	end = (uintptr_t)va + len;
	__asm__ volatile ("dsb sy" ::: "memory");
	for (; at < end; at += line) {
		__asm__ volatile ("dc civac, %0" :: "r"(at) : "memory");
	}
	__asm__ volatile ("dsb sy" ::: "memory");
#else
	(void)va;
	(void)len;
	__asm__ volatile ("" ::: "memory");
#endif
}

static bool
mi8_tpg_wait(vm_offset_t base, uint32_t off, uint32_t mask, uint32_t want, unsigned us)
{
	for (unsigned waited = 0; waited <= us; waited += 10) {
		if ((rd(base + off) & mask) == want) {
			return true;
		}
		delay(10);
	}
	return false;
}

static bool
mi8_tpg_wait_clear(vm_offset_t base, uint32_t off, uint32_t mask, unsigned us)
{
	return mi8_tpg_wait(base, off, mask, 0, us);
}

static bool
mi8_tpg_wait_set(vm_offset_t base, uint32_t off, uint32_t mask, unsigned us)
{
	return mi8_tpg_wait(base, off, mask, mask, us);
}

static void
mi8_tpg_mmio_wr(vm_offset_t base, uint32_t off, uint32_t value)
{
	wr(base + off, value);
	settle();
}

static bool
mi8_tpg_smmu_wr_expect(struct mi8_tpg_smmu *s, uint32_t off, uint32_t value,
    uint32_t mask, const char *what)
{
	mi8_tpg_mmio_wr(s->base, off, value);
	uint32_t got = rd(s->base + off);
	if ((got & mask) != (value & mask)) {
		say("mi8cam: tpg smmu %s +%#x wrote %#x read %#x mask %#x\n",
		    what, off, value, got, mask);
		return false;
	}
	return true;
}

static bool
mi8_tpg_smmu_tlb_sync(struct mi8_tpg_smmu *s)
{
	mi8_tpg_mmio_wr(s->base, s->cb_off + MI8_TPG_CB_TLBIALL, 0);
	mi8_tpg_mmio_wr(s->base, s->cb_off + MI8_TPG_CB_TLBSYNC, 1);
	if (!mi8_tpg_wait_clear(s->base, s->cb_off + MI8_TPG_CB_TLBSTATUS, 1, 1000)) {
		say("mi8cam: tpg smmu TLB sync timed out cb=%u\n", s->bank);
		return false;
	}
	return true;
}

static void
mi8_tpg_smmu_fault_read(const struct mi8_tpg_smmu *s, struct mi8_tpg_fault *f)
{
	memset(f, 0, sizeof(*f));
	if (!s->base || s->bank < 0) {
		return;
	}
	f->fsr = rd(s->base + s->cb_off + MI8_TPG_CB_FSR);
	f->far = (uint64_t)rd(s->base + s->cb_off + MI8_TPG_CB_FAR) |
	    ((uint64_t)rd(s->base + s->cb_off + MI8_TPG_CB_FAR + 4) << 32);
	f->gfsr = rd(s->base + MI8_TPG_SMMU_GFSR);
	f->gfar = (uint64_t)rd(s->base + 0x40) | ((uint64_t)rd(s->base + 0x44) << 32);
	f->sgfsynr1 = rd(s->base + 0x54);
}

static int
mi8_tpg_smmu_stop(struct mi8_tpg_smmu *s)
{
	bool safe = true, restored = true;
	uint32_t got;
	unsigned i;

	if (s->stopped) {
		return s->safe ? 0 : EIO;
	}
	s->stopped = true;
	if (!s->lock_held || !s->mapped) {
		s->safe = true;
		s->restored = true;
		if (s->tables_allocated) {
			kmem_free(kernel_map, s->tables, s->tables_size);
			s->tables_allocated = false;
		}
		if (s->lock_held) {
			lck_mtx_unlock(&wsmmu_lock);
			s->lock_held = false;
		}
		return 0;
	}

	/* Revoke routes before touching a context or its backing pages. */
	for (i = 0; i < MI8_TPG_SIDS; i++) {
		if (s->smr_written[i]) {
			mi8_tpg_mmio_wr(s->base, MI8_TPG_SMMU_SMR(s->slots[i]), s->old_smr[i]);
			got = rd(s->base + MI8_TPG_SMMU_SMR(s->slots[i]));
			if (got & 0x80000000u) {
				say("mi8cam: tpg smmu SMR%u did not revoke: %#x\n", s->slots[i], got);
				safe = false;
			}
			if (got != s->old_smr[i]) {
				restored = false;
			}
		}
	}
	for (i = 0; i < MI8_TPG_SIDS; i++) {
		if (s->s2cr_written[i]) {
			uint32_t at = MI8_TPG_SMMU_S2CR(s->slots[i]);
			mi8_tpg_mmio_wr(s->base, at, s->old_s2cr[i]);
			got = rd(s->base + at);
			if ((got & 0x300ffu) != (s->old_s2cr[i] & 0x300ffu)) {
				uint32_t fault = (2u << 16) | 0xffu;
				mi8_tpg_mmio_wr(s->base, at, fault);
				got = rd(s->base + at);
				if ((got & 0x300ffu) != fault) {
					say("mi8cam: tpg smmu S2CR%u restore read %#x old %#x\n",
					    s->slots[i], got, s->old_s2cr[i]);
				}
				restored = false;
			}
		}
	}

	if (s->bank_written) {
		mi8_tpg_mmio_wr(s->base, s->cb_off + MI8_TPG_CB_SCTLR, 0);
		got = rd(s->base + s->cb_off + MI8_TPG_CB_SCTLR);
		if (got & 1u) {
			say("mi8cam: tpg smmu cb=%u did not disable SCTLR=%#x\n", s->bank, got);
			safe = false;
		}
		if (safe && !mi8_tpg_smmu_tlb_sync(s)) {
			safe = false;
		}
		if (safe) {
			uint32_t fsr = rd(s->base + s->cb_off + MI8_TPG_CB_FSR);
			uint32_t clear = fsr & MI8_TPG_SMMU_FSR_STD;
			if (clear) {
				mi8_tpg_mmio_wr(s->base, s->cb_off + MI8_TPG_CB_FSR, clear);
				fsr = rd(s->base + s->cb_off + MI8_TPG_CB_FSR);
			}
			if (fsr & ~MI8_TPG_SMMU_FSR_IDLE) {
				say("mi8cam: tpg smmu cb=%u FSR not clear after disable: %#x\n", s->bank, fsr);
				restored = false;
			}
		}
		if (!mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TCR2, s->old_tcr2,
		    ~0u, "restore TCR2") ||
		    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TCR, s->old_tcr,
		    ~0u, "restore TCR") ||
		    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TTBR0 + 4, s->old_ttbr0_hi,
		    ~0u, "restore TTBR0 hi") ||
		    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TTBR0, s->old_ttbr0_lo,
		    ~0u, "restore TTBR0 lo") ||
		    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TTBR1 + 4, s->old_ttbr1_hi,
		    ~0u, "restore TTBR1 hi") ||
		    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TTBR1, s->old_ttbr1_lo,
		    ~0u, "restore TTBR1 lo") ||
		    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_MAIR0, s->old_mair0,
		    ~0u, "restore MAIR0") ||
		    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_MAIR1, s->old_mair1,
		    ~0u, "restore MAIR1") ||
		    !mi8_tpg_smmu_wr_expect(s, MI8_TPG_SMMU_CBA2R(s->bank), s->old_cba2r,
		    1u, "restore CBA2R") ||
		    !mi8_tpg_smmu_wr_expect(s, MI8_TPG_SMMU_CBAR(s->bank), s->old_cbar,
		    MI8_TPG_SMMU_CBAR_MASK, "restore CBAR")) {
			restored = false;
		}
		mi8_tpg_mmio_wr(s->base, s->cb_off + MI8_TPG_CB_SCTLR, s->old_sctlr);
		got = rd(s->base + s->cb_off + MI8_TPG_CB_SCTLR);
		if (got & 1u) {
			say("mi8cam: tpg smmu cb=%u restored SCTLR unexpectedly enabled: %#x\n", s->bank, got);
			safe = false;
		}
		if ((got & MI8_TPG_SMMU_SCTLR_MASK) != (s->old_sctlr & MI8_TPG_SMMU_SCTLR_MASK)) {
			restored = false;
		}
	}
	s->safe = safe;
	s->restored = safe && restored;
	say("mi8cam: tpg smmu cleanup bank=%d routes_inert=%s exact_restore=%s\n",
	    s->bank, safe ? "yes" : "NO", s->restored ? "yes" : "no");
	if (safe && s->tables_allocated) {
		kmem_free(kernel_map, s->tables, s->tables_size);
		s->tables_allocated = false;
	}
	if (!safe) {
		s->retained = true;
	}
	ml_io_unmap(s->base, MI8_TPG_SMMU_MAP_BYTES);
	s->mapped = false;
	s->base = 0;
	lck_mtx_unlock(&wsmmu_lock);
	s->lock_held = false;
	return s->safe ? 0 : EIO;
}

static int
mi8_tpg_smmu_setup(struct mi8_tpg_smmu *s, vm_offset_t buffer, uint32_t bytes)
{
	int error = EIO;
	uint64_t root_pa, l2_pa, l3_pa;
	volatile uint64_t *root, *l2;
	uint32_t smr, s2cr;
	bool used[MI8_TPG_SMMU_MAX_CB];
	unsigned i, free_slots = 0, no = 0;
	unsigned free_smr[MI8_TPG_SMMU_MAX_SMR];

	memset(s, 0, sizeof(*s));
	s->bank = -1;
	s->safe = true;
	s->restored = true;
	unsigned l3_pages = (bytes + MI8_TPG_SMMU_L3_BYTES - 1) / MI8_TPG_SMMU_L3_BYTES;
	unsigned tables_needed = 2 + l3_pages;
	if (!buffer || !bytes || (bytes & (PAGE_SIZE - 1)) ||
	    l3_pages == 0 || tables_needed > MI8_TPG_SMMU_MAX_TABLES ||
	    (MI8_TPG_SMMU_32BIT_IOVA & 0x1fffffu)) {
		return EINVAL;
	}
	s->table_pages = tables_needed;
	s->tables_size = (vm_size_t)tables_needed * PAGE_SIZE;
	if (kmem_alloc(kernel_map, &s->tables, s->tables_size,
	    KMA_KOBJECT | KMA_DATA | KMA_ZERO, VM_KERN_MEMORY_IOKIT) != KERN_SUCCESS) {
		say("mi8cam: tpg no memory for SMMU page tables\n");
		return ENOMEM;
	}
	s->tables_allocated = true;

	lck_mtx_lock(&wsmmu_lock);
	s->lock_held = true;
	s->base = ml_io_map_unmappable(MI8_TPG_SMMU_PA, MI8_TPG_SMMU_MAP_BYTES, VM_WIMG_IO);
	if (!s->base) {
		say("mi8cam: tpg apps SMMU could not be mapped\n");
		error = ENOMEM;
		goto fail;
	}
	s->mapped = true;
	s->scr0 = rd(s->base + MI8_TPG_SMMU_SCR0);
	s->idr0 = rd(s->base + MI8_TPG_SMMU_IDR0);
	s->idr1 = rd(s->base + MI8_TPG_SMMU_IDR1);
	s->gfsr = rd(s->base + MI8_TPG_SMMU_GFSR);
	say("mi8cam: tpg smmu scr0=%#x idr0=%#x idr1=%#x gfsr=%#x\n",
	    s->scr0, s->idr0, s->idr1, s->gfsr);
	if (s->gfsr != 0 || (s->scr0 & 1u) || !(s->scr0 & (1u << 10)) ||
	    (s->scr0 & 8u) || (s->idr1 >> 31) != 0) {
		say("mi8cam: tpg smmu preconditions refused; no register writes\n");
		error = EIO;
		goto fail;
	}
	s->nsmr = s->idr0 & 0xffu;
	s->ncb = s->idr1 & 0xffu;
	s->ns2cb = (s->idr1 >> 16) & 0xffu;
	s->cb_base = (1u << (((s->idr1 >> 28) & 7u) + 1u)) * MI8_TPG_SMMU_PAGES;
	if (s->nsmr < MI8_TPG_SIDS || s->nsmr > MI8_TPG_SMMU_MAX_SMR ||
	    s->ncb <= s->ns2cb || s->ncb > MI8_TPG_SMMU_MAX_CB ||
	    s->cb_base < 0x2000u ||
	    s->cb_base + s->ncb * MI8_TPG_SMMU_PAGES > MI8_TPG_SMMU_MAP_BYTES ||
	    MI8_TPG_SMMU_SMR(s->nsmr - 1) >= MI8_TPG_SMMU_S2CR(0)) {
		say("mi8cam: tpg smmu unexpected geometry smr=%u cb=%u first=%u base=%#x\n",
		    s->nsmr, s->ncb, s->ns2cb, s->cb_base);
		error = ENOTSUP;
		goto fail;
	}
	memset(used, 0, sizeof(used));

	/*
	 * An existing valid SMR that matches any of our six streams is an
	 * owner conflict.  Never repoint or add a duplicate match group.
	 * Invalid entries are only candidates; any context named by a stale
	 * S2CR is treated as used until its owner repairs/restores it.
	 */
	for (i = 0; i < s->nsmr; i++) {
		smr = rd(s->base + MI8_TPG_SMMU_SMR(i));
		s2cr = rd(s->base + MI8_TPG_SMMU_S2CR(i));
		unsigned ctx = s2cr & 0xffu;
		if (smr & 0x80000000u) {
			uint32_t mask = (smr >> 16) & 0x7fffu;
			unsigned k;
			for (k = 0; k < MI8_TPG_SIDS; k++) {
				if ((((smr & 0x7fffu) ^ mi8_tpg_streams[k]) & ~mask) == 0) {
					say("mi8cam: tpg stream %#x already owned by SMR%u (%#x/%#x)\n",
					    mi8_tpg_streams[k], i, smr, s2cr);
					error = EEXIST;
					goto fail;
				}
			}
			if (ctx < s->ncb) {
				used[ctx] = true;
			}
		} else {
			if (((s2cr >> 16) & 3u) == 0 && ctx < s->ncb) {
				used[ctx] = true;
			}
			if (i != 8) {
				free_smr[free_slots++] = i;
			}
		}
	}
	if (free_slots < MI8_TPG_SIDS) {
		say("mi8cam: tpg smmu only %u free SMRs\n", free_slots);
		error = ENOSPC;
		goto fail;
	}
	/* Take the highest free entries, away from this tree's low-slot claims. */
	for (i = 0; i < MI8_TPG_SIDS; i++) {
		s->slots[i] = free_smr[free_slots - 1 - i];
	}

	/* Leave context banks 43/44 to this tree's audio and Wi-Fi owners. */
	for (i = s->ncb; i-- > s->ns2cb;) {
		uint32_t cb = s->cb_base + i * MI8_TPG_SMMU_PAGES;
		uint32_t cbar, cba2r, sctlr, fsr;
		if (i == 43 || i == 44 || used[i]) {
			continue;
		}
		cbar = rd(s->base + MI8_TPG_SMMU_CBAR(i));
		cba2r = rd(s->base + MI8_TPG_SMMU_CBA2R(i));
		sctlr = rd(s->base + cb + MI8_TPG_CB_SCTLR);
		fsr = rd(s->base + cb + MI8_TPG_CB_FSR);
		if (cbar == 0 && cba2r == 0 && !(sctlr & 1u) &&
		    !(fsr & ~MI8_TPG_SMMU_FSR_IDLE)) {
			s->bank = (int)i;
			s->cb_off = cb;
			break;
		}
		no++;
	}
	if (s->bank < 0) {
		say("mi8cam: tpg smmu no unclaimed context bank (%u busy of %u)\n", no, s->ncb);
		error = ENODEV;
		goto fail;
	}

	/* Build only the exact page range behind the 32-bit window. */
	root = (volatile uint64_t *)s->tables;
	l2 = (volatile uint64_t *)(s->tables + PAGE_SIZE);
	root_pa = kvtophys(s->tables);
	l2_pa = kvtophys(s->tables + PAGE_SIZE);
	l3_pa = kvtophys(s->tables + 2 * PAGE_SIZE);
	for (unsigned t = 0; t < tables_needed; t++) {
		uint64_t pa = kvtophys(s->tables + (vm_offset_t)t * PAGE_SIZE);
		if (!pa || (pa & 0xfffull) || pa >= (1ull << 36)) {
			say("mi8cam: tpg bad SMMU table %u physical address %#llx\n",
			    t, (unsigned long long)pa);
			error = EFAULT;
			goto fail;
		}
	}
	s->table_root_pa = (uint32_t)root_pa;
	s->table_l2_pa = (uint32_t)l2_pa;
	s->table_l3_pa = (uint32_t)l3_pa;
	memset((void *)s->tables, 0, s->tables_size);
	root[MI8_TPG_SMMU_32BIT_IOVA >> 30] = l2_pa | 3u;
	for (unsigned j = 0; j < l3_pages; j++) {
		uint64_t pa = kvtophys(s->tables + (vm_offset_t)(2 + j) * PAGE_SIZE);
		unsigned index = ((MI8_TPG_SMMU_32BIT_IOVA >> 21) & 511u) + j;
		if (index >= 512u) {
			say("mi8cam: tpg SMMU window exceeds one L2 table\n");
			error = ENOSPC;
			goto fail;
		}
		l2[index] = pa | 3u;
	}
	for (vm_offset_t off = 0; off < bytes; off += PAGE_SIZE) {
		uint64_t pa = kvtophys(buffer + off);
		if (!pa || (pa & 0xfffull) || pa >= (1ull << 36) ||
		    pa + PAGE_SIZE > (1ull << 36)) {
			say("mi8cam: tpg buffer page %#llx has no usable physical address %#llx\n",
			    (unsigned long long)off, (unsigned long long)pa);
			error = EFAULT;
			goto fail;
		}
		for (uint32_t sub = 0; sub < PAGE_SIZE && off + sub < bytes; sub += 4096u) {
			uint64_t linear = off + sub;
			unsigned segment = (unsigned)(linear >> 21);
			uint64_t *table = (uint64_t *)(s->tables + (vm_offset_t)(2 + segment) * PAGE_SIZE);
			table[(linear >> 12) & 511u] = (pa + sub) | MI8_TPG_SMMU_PTE;
		}
	}
	{
		unsigned segment = (unsigned)((bytes - 1) >> 21);
		uint64_t *table = (uint64_t *)(s->tables + (vm_offset_t)(2 + segment) * PAGE_SIZE);
		unsigned used = (unsigned)(((bytes - segment * MI8_TPG_SMMU_L3_BYTES) + 4095u) >> 12);
		if (used < 512u && table[used] != 0) {
		say("mi8cam: tpg SMMU guard entry is not empty\n");
		error = EFAULT;
		goto fail;
		}
	}
	mi8_tpg_cache_sync((const void *)s->tables, s->tables_size);

	s->old_cbar = rd(s->base + MI8_TPG_SMMU_CBAR(s->bank));
	s->old_cba2r = rd(s->base + MI8_TPG_SMMU_CBA2R(s->bank));
	s->old_sctlr = rd(s->base + s->cb_off + MI8_TPG_CB_SCTLR);
	s->old_tcr2 = rd(s->base + s->cb_off + MI8_TPG_CB_TCR2);
	s->old_ttbr0_lo = rd(s->base + s->cb_off + MI8_TPG_CB_TTBR0);
	s->old_ttbr0_hi = rd(s->base + s->cb_off + MI8_TPG_CB_TTBR0 + 4);
	s->old_ttbr1_lo = rd(s->base + s->cb_off + MI8_TPG_CB_TTBR1);
	s->old_ttbr1_hi = rd(s->base + s->cb_off + MI8_TPG_CB_TTBR1 + 4);
	s->old_tcr = rd(s->base + s->cb_off + MI8_TPG_CB_TCR);
	s->old_mair0 = rd(s->base + s->cb_off + MI8_TPG_CB_MAIR0);
	s->old_mair1 = rd(s->base + s->cb_off + MI8_TPG_CB_MAIR1);
	s->old_fsr = rd(s->base + s->cb_off + MI8_TPG_CB_FSR);
	for (i = 0; i < MI8_TPG_SIDS; i++) {
		s->slot_used[i] = true;
		s->old_smr[i] = rd(s->base + MI8_TPG_SMMU_SMR(s->slots[i]));
		s->old_s2cr[i] = rd(s->base + MI8_TPG_SMMU_S2CR(s->slots[i]));
		if (s->old_smr[i] & 0x80000000u) {
			say("mi8cam: tpg free SMR%u became valid %#x\n", s->slots[i], s->old_smr[i]);
			error = EBUSY;
			goto fail;
		}
	}
	say("mi8cam: tpg smmu bank=%d slots=%u,%u,%u,%u,%u,%u tables=%#x/%#x/%#x\n",
	    s->bank, s->slots[0], s->slots[1], s->slots[2], s->slots[3], s->slots[4],
	    s->slots[5], s->table_root_pa, s->table_l2_pa, s->table_l3_pa);

	s->bank_written = true;
	if (!mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_SCTLR, 0, 1u, "disable SCTLR") ||
	    !mi8_tpg_smmu_wr_expect(s, MI8_TPG_SMMU_CBAR(s->bank), MI8_TPG_SMMU_CBAR_VALUE,
	    MI8_TPG_SMMU_CBAR_MASK, "CBAR") ||
	    !mi8_tpg_smmu_wr_expect(s, MI8_TPG_SMMU_CBA2R(s->bank), 1, 1u, "CBA2R") ||
	    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TCR2, MI8_TPG_SMMU_TCR2,
	    MI8_TPG_SMMU_TCR2_MASK, "TCR2") ||
	    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TCR, MI8_TPG_SMMU_TCR,
	    MI8_TPG_SMMU_TCR_MASK, "TCR") ||
	    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TTBR0 + 4,
	    (uint32_t)(root_pa >> 32) | ((uint32_t)s->bank << 16), ~0u, "TTBR0 hi") ||
	    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TTBR0, (uint32_t)root_pa,
	    ~0u, "TTBR0 lo") ||
	    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TTBR1 + 4, 0, ~0u, "TTBR1 hi") ||
	    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_TTBR1, 0, ~0u, "TTBR1 lo") ||
	    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_MAIR0, MI8_TPG_SMMU_MAIR0,
	    ~0u, "MAIR0") ||
	    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_MAIR1, 0, ~0u, "MAIR1")) {
		goto fail;
	}
	s->sctlr_written = true;
	if (!mi8_tpg_smmu_tlb_sync(s) ||
	    !mi8_tpg_smmu_wr_expect(s, s->cb_off + MI8_TPG_CB_SCTLR, MI8_TPG_SMMU_SCTLR,
	    MI8_TPG_SMMU_SCTLR_MASK, "SCTLR")) {
		goto fail;
	}
	for (i = 0; i < MI8_TPG_SIDS; i++) {
		uint32_t at_s2 = MI8_TPG_SMMU_S2CR(s->slots[i]);
		uint32_t at_smr = MI8_TPG_SMMU_SMR(s->slots[i]);
		if (!mi8_tpg_smmu_wr_expect(s, at_s2, (uint32_t)s->bank, 0x300ffu, "S2CR")) {
			goto fail;
		}
		s->s2cr_written[i] = true;
		if (!mi8_tpg_smmu_wr_expect(s, at_smr, 0x80000000u | mi8_tpg_streams[i],
		    ~0u, "SMR")) {
			goto fail;
		}
		s->smr_written[i] = true;
		s->sids_written++;
	}
	if (rd(s->base + MI8_TPG_SMMU_GFSR) != 0 ||
	    (rd(s->base + s->cb_off + MI8_TPG_CB_FSR) & ~MI8_TPG_SMMU_FSR_IDLE) != 0) {
		say("mi8cam: tpg SMMU fault after route install GFSR=%#x FSR=%#x\n",
		    rd(s->base + MI8_TPG_SMMU_GFSR),
		    rd(s->base + s->cb_off + MI8_TPG_CB_FSR));
		error = EIO;
		goto fail;
	}
	return 0;

fail:
	(void)mi8_tpg_smmu_stop(s);
	return error;
}

static int
mi8_tpg_hw_open(struct mi8_tpg_hw *h)
{
	vm_offset_t map;

	memset(h, 0, sizeof(*h));
	/*
	 * ml_io_map_unmappable() offsets its returned pointer into the first
	 * 16 KiB kernel page.  ml_io_unmap() must receive the aligned mapping
	 * base and the whole aligned span or pmap_remove() panics.  Keep both
	 * separately and hand the actual register bases to the rest of the
	 * driver.  A fresh boot observed the GCC page and the CSID/IFE pages
	 * straddling 16 KiB boundaries.
	 */
	map = MI8_TPG_MAP_DOWN(MI8_TPG_GCC_PA);
	h->gcc_map_size = MI8_TPG_MAP_SPAN(MI8_TPG_GCC_PA, 0x1000);
	h->gcc_map = ml_io_map_unmappable(map, h->gcc_map_size, VM_WIMG_IO);
	h->gcc_mapped = h->gcc_map != 0;
	if (h->gcc_map) h->gcc = h->gcc_map + (MI8_TPG_GCC_PA - map);

	map = MI8_TPG_MAP_DOWN(MI8_TPG_CAMCC_PA);
	h->camcc_map_size = MI8_TPG_MAP_SPAN(MI8_TPG_CAMCC_PA, MI8_TPG_CAMCC_SIZE);
	h->camcc_map = ml_io_map_unmappable(map, h->camcc_map_size, VM_WIMG_IO);
	h->camcc_mapped = h->camcc_map != 0;
	if (h->camcc_map) h->camcc = h->camcc_map + (MI8_TPG_CAMCC_PA - map);

	map = MI8_TPG_MAP_DOWN(MI8_TPG_VFE_PA);
	h->vfe_map_size = MI8_TPG_MAP_SPAN(MI8_TPG_VFE_PA, MI8_TPG_VFE_SIZE);
	h->vfe_map = ml_io_map_unmappable(map, h->vfe_map_size, VM_WIMG_IO);
	h->vfe_mapped = h->vfe_map != 0;
	if (h->vfe_map) h->vfe = h->vfe_map + (MI8_TPG_VFE_PA - map);

	map = MI8_TPG_MAP_DOWN(MI8_TPG_CSID_PA);
	h->csid_map_size = MI8_TPG_MAP_SPAN(MI8_TPG_CSID_PA, MI8_TPG_CSID_SIZE);
	h->csid_map = ml_io_map_unmappable(map, h->csid_map_size, VM_WIMG_IO);
	h->csid_mapped = h->csid_map != 0;
	if (h->csid_map) h->csid = h->csid_map + (MI8_TPG_CSID_PA - map);

	if (!h->gcc || !h->camcc || !h->vfe || !h->csid) {
		say("mi8cam: tpg block maps failed gcc=%d camcc=%d vfe=%d csid=%d\n",
		    h->gcc_mapped, h->camcc_mapped, h->vfe_mapped, h->csid_mapped);
		return ENOMEM;
	}
	if (rd(h->gcc + MI8_TPG_GCC_AHB) & MI8_TPG_CBCR_OFF) {
		say("mi8cam: tpg GCC CAMERA_AHB is off; no camera write made\n");
		return ENODEV;
	}
	return 0;
}

static void
mi8_tpg_hw_close(struct mi8_tpg_hw *h)
{
	if (h->csid_mapped) ml_io_unmap(h->csid_map, h->csid_map_size);
	if (h->vfe_mapped) ml_io_unmap(h->vfe_map, h->vfe_map_size);
	if (h->camcc_mapped) ml_io_unmap(h->camcc_map, h->camcc_map_size);
	if (h->gcc_mapped) ml_io_unmap(h->gcc_map, h->gcc_map_size);
	memset(h, 0, sizeof(*h));
}

static int
mi8_tpg_clocks_up(struct mi8_tpg_hw *h)
{
	unsigned i;

	h->old_xo = rd(h->gcc + MI8_TPG_GCC_XO);
	h->old_axi = rd(h->gcc + MI8_TPG_GCC_AXI);
	h->old_top = rd(h->camcc + MI8_TPG_TITAN_GDSCR);
	h->old_ife = rd(h->camcc + MI8_TPG_IFE0_GDSCR);
	say("mi8cam: tpg clock entry XO=%#x AXI=%#x top=%#x ife=%#x\n",
	    h->old_xo, h->old_axi, h->old_top, h->old_ife);
	if (h->old_xo & MI8_TPG_CBCR_OFF) {
		h->xo_owned = true;
		mi8_tpg_mmio_wr(h->gcc, MI8_TPG_GCC_XO, h->old_xo | MI8_TPG_CBCR_ENABLE);
		if (!mi8_tpg_wait_clear(h->gcc, MI8_TPG_GCC_XO, MI8_TPG_CBCR_OFF, 500)) {
			say("mi8cam: tpg GCC CAMERA_XO did not start %#x\n", rd(h->gcc + MI8_TPG_GCC_XO));
			return EIO;
		}
	}
	if (!(h->old_axi & MI8_TPG_CBCR_ENABLE)) {
		h->axi_owned = true;
		mi8_tpg_mmio_wr(h->gcc, MI8_TPG_GCC_AXI, h->old_axi | MI8_TPG_CBCR_ENABLE);
		/* AXI is a voted branch; its status is allowed to lag. */
		(void)mi8_tpg_wait_clear(h->gcc, MI8_TPG_GCC_AXI, MI8_TPG_CBCR_OFF, 500);
	}
	say("mi8cam: tpg GCC CAMERA_XO=%#x AXI=%#x\n",
	    rd(h->gcc + MI8_TPG_GCC_XO), rd(h->gcc + MI8_TPG_GCC_AXI));

	if (!(h->old_top & MI8_TPG_GDSC_PWR_ON)) {
		h->top_owned = true;
		mi8_tpg_mmio_wr(h->camcc, MI8_TPG_TITAN_GDSCR, h->old_top & ~MI8_TPG_GDSC_COLLAPSE);
		if (!mi8_tpg_wait_set(h->camcc, MI8_TPG_TITAN_GDSCR, MI8_TPG_GDSC_PWR_ON, 10000)) {
			say("mi8cam: tpg titan_top did not power on GDSCR=%#x cfg=%#x\n",
			    rd(h->camcc + MI8_TPG_TITAN_GDSCR),
			    rd(h->camcc + MI8_TPG_TITAN_GDSCR + 4));
			return EIO;
		}
	}
	if (!(h->old_ife & MI8_TPG_GDSC_PWR_ON)) {
		h->ife_owned = true;
		mi8_tpg_mmio_wr(h->camcc, MI8_TPG_IFE0_GDSCR, h->old_ife & ~MI8_TPG_GDSC_COLLAPSE);
		if (!mi8_tpg_wait_set(h->camcc, MI8_TPG_IFE0_GDSCR, MI8_TPG_GDSC_PWR_ON, 10000)) {
			say("mi8cam: tpg ife_0 did not power on GDSCR=%#x cfg=%#x\n",
			    rd(h->camcc + MI8_TPG_IFE0_GDSCR),
			    rd(h->camcc + MI8_TPG_IFE0_GDSCR + 4));
			return EIO;
		}
	}
	say("mi8cam: tpg titan_top=%#x ife_0=%#x\n",
	    rd(h->camcc + MI8_TPG_TITAN_GDSCR), rd(h->camcc + MI8_TPG_IFE0_GDSCR));

	for (i = 0; i < MI8_TPG_NRCG; i++) {
		uint32_t cmd = mi8_tpg_rcgs[i].cmd;
		uint32_t old = rd(h->camcc + cmd);
		uint32_t old_cfg = rd(h->camcc + cmd + 4);

		h->old_rcg_cmd[i] = old;
		h->old_rcg_cfg[i] = old_cfg;
		h->nrcg = i + 1;
		mi8_tpg_mmio_wr(h->camcc, cmd + 4, 0);
		mi8_tpg_mmio_wr(h->camcc, cmd, rd(h->camcc + cmd) | MI8_TPG_RCG_UPDATE);
		bool upd = mi8_tpg_wait_clear(h->camcc, cmd, MI8_TPG_RCG_UPDATE, 1000);
		mi8_tpg_mmio_wr(h->camcc, cmd, rd(h->camcc + cmd) | MI8_TPG_RCG_ROOT_EN);
		bool on = mi8_tpg_wait_clear(h->camcc, cmd, MI8_TPG_RCG_ROOT_OFF, 1000);
		say("mi8cam: tpg rcg %s was cmd=%#x cfg=%#x now cmd=%#x cfg=%#x%s%s\n",
		    mi8_tpg_rcgs[i].name, old, old_cfg, rd(h->camcc + cmd),
		    rd(h->camcc + cmd + 4), upd ? "" : " UPDATE_STUCK",
		    on ? "" : " ROOT_OFF");
		if (!upd || !on) {
			return EIO;
		}
	}
	for (i = 0; i < MI8_TPG_NBR; i++) {
		uint32_t off = mi8_tpg_branches[i].cbcr;
		uint32_t old = rd(h->camcc + off);

		h->old_branch[i] = old;
		h->nbr = i + 1;
		mi8_tpg_mmio_wr(h->camcc, off, old | MI8_TPG_CBCR_ENABLE);
		if (!mi8_tpg_wait_clear(h->camcc, off, MI8_TPG_CBCR_OFF, 1000)) {
			say("mi8cam: tpg branch %s did not start cbcr=%#x\n",
			    mi8_tpg_branches[i].name, rd(h->camcc + off));
			return EIO;
		}
	}
	say("mi8cam: tpg %u clock roots and %u branches running; VFE0=%#x CSID0=%#x\n",
	    h->nrcg, h->nbr, rd(h->vfe), rd(h->csid));
	return 0;
}

static bool
mi8_tpg_clocks_down(struct mi8_tpg_hw *h)
{
	bool ok = true;
	unsigned i;

	/* Branches first, then their roots.  Restore every value we wrote. */
	for (i = h->nbr; i-- > 0;) {
		uint32_t off = mi8_tpg_branches[i].cbcr;
		uint32_t old = h->old_branch[i];
		uint32_t got;
		mi8_tpg_mmio_wr(h->camcc, off, old);
		got = rd(h->camcc + off);
		if (!(old & MI8_TPG_CBCR_ENABLE)) {
			if (!mi8_tpg_wait_set(h->camcc, off, MI8_TPG_CBCR_OFF, 500) ||
			    (got & MI8_TPG_CBCR_ENABLE)) {
				say("mi8cam: tpg branch %s restore failed (%#x -> %#x)\n",
				    mi8_tpg_branches[i].name, old, got);
				ok = false;
			}
		} else if ((got & MI8_TPG_CBCR_ENABLE) == 0) {
			say("mi8cam: tpg branch %s unexpectedly off after restore %#x\n",
			    mi8_tpg_branches[i].name, got);
			ok = false;
		}
	}
	for (i = h->nrcg; i-- > 0;) {
		uint32_t cmd = mi8_tpg_rcgs[i].cmd;
		uint32_t old = h->old_rcg_cmd[i];
		uint32_t got;

		if (!(old & MI8_TPG_RCG_ROOT_EN)) {
			mi8_tpg_mmio_wr(h->camcc, cmd, rd(h->camcc + cmd) & ~MI8_TPG_RCG_ROOT_EN);
			/*
			 * ROOT_OFF (bit 31) is not asserted on every stopped root
			 * on this SoC (device run: ife_0/ife_0_csid read 0).
			 * Verify the actual restore below instead of requiring
			 * that status bit; ROOT_EN (bit 1) is the control.
			 */
			(void)mi8_tpg_wait_set(h->camcc, cmd, MI8_TPG_RCG_ROOT_OFF, 1000);
		}
		mi8_tpg_mmio_wr(h->camcc, cmd + 4, h->old_rcg_cfg[i]);
		mi8_tpg_mmio_wr(h->camcc, cmd, rd(h->camcc + cmd) | MI8_TPG_RCG_UPDATE);
		if (!mi8_tpg_wait_clear(h->camcc, cmd, MI8_TPG_RCG_UPDATE, 1000)) {
			say("mi8cam: tpg rcg %s restore update stuck %#x\n",
			    mi8_tpg_rcgs[i].name, rd(h->camcc + cmd));
			ok = false;
		}
		mi8_tpg_mmio_wr(h->camcc, cmd, old);
		got = rd(h->camcc + cmd);
		if (got != old || rd(h->camcc + cmd + 4) != h->old_rcg_cfg[i]) {
			say("mi8cam: tpg rcg %s restore mismatch cmd %#x/%#x cfg %#x/%#x\n",
			    mi8_tpg_rcgs[i].name, got, old, rd(h->camcc + cmd + 4),
			    h->old_rcg_cfg[i]);
			ok = false;
		}
	}
	if (h->ife_owned) {
		mi8_tpg_mmio_wr(h->camcc, MI8_TPG_IFE0_GDSCR, h->old_ife);
		if (!mi8_tpg_wait_clear(h->camcc, MI8_TPG_IFE0_GDSCR, MI8_TPG_GDSC_PWR_ON, 10000)) {
			say("mi8cam: tpg ife_0 did not collapse %#x\n", rd(h->camcc + MI8_TPG_IFE0_GDSCR));
			ok = false;
		}
	}
	if (h->top_owned) {
		mi8_tpg_mmio_wr(h->camcc, MI8_TPG_TITAN_GDSCR, h->old_top);
		if (!mi8_tpg_wait_clear(h->camcc, MI8_TPG_TITAN_GDSCR, MI8_TPG_GDSC_PWR_ON, 10000)) {
			say("mi8cam: tpg titan_top did not collapse %#x\n", rd(h->camcc + MI8_TPG_TITAN_GDSCR));
			ok = false;
		}
	}
	if (h->axi_owned) {
		uint32_t got;
		mi8_tpg_mmio_wr(h->gcc, MI8_TPG_GCC_AXI, h->old_axi);
		got = rd(h->gcc + MI8_TPG_GCC_AXI);
		/* AXI is voted; the status may lag while the branch has no vote. */
		if (got != h->old_axi) {
			(void)mi8_tpg_wait_set(h->gcc, MI8_TPG_GCC_AXI, MI8_TPG_CBCR_OFF, 500);
			got = rd(h->gcc + MI8_TPG_GCC_AXI);
		}
		if ((got & ~MI8_TPG_CBCR_OFF) != (h->old_axi & ~MI8_TPG_CBCR_OFF)) {
			say("mi8cam: tpg GCC CAMERA_AXI restore mismatch %#x/%#x\n", got, h->old_axi);
			ok = false;
		}
	}
	if (h->xo_owned) {
		mi8_tpg_mmio_wr(h->gcc, MI8_TPG_GCC_XO, h->old_xo);
		if (!mi8_tpg_wait_set(h->gcc, MI8_TPG_GCC_XO, MI8_TPG_CBCR_OFF, 500) ||
		    rd(h->gcc + MI8_TPG_GCC_XO) != h->old_xo) {
			say("mi8cam: tpg GCC CAMERA_XO restore mismatch %#x/%#x\n",
			    rd(h->gcc + MI8_TPG_GCC_XO), h->old_xo);
			ok = false;
		}
	}
	say("mi8cam: tpg clock restore=%s final XO=%#x AXI=%#x top=%#x ife=%#x\n",
	    ok ? "yes" : "NO", rd(h->gcc + MI8_TPG_GCC_XO), rd(h->gcc + MI8_TPG_GCC_AXI),
	    rd(h->camcc + MI8_TPG_TITAN_GDSCR), rd(h->camcc + MI8_TPG_IFE0_GDSCR));
	return ok;
}

static int
mi8_tpg_stream_up(struct mi8_tpg_hw *h, uint32_t iova)
{
	uint32_t v;
	bool vok, cok, ru;
	unsigned i;

	/* Both block resets, masks and status clears are from reference cam_c3. */
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_IRQ_MASK0, 1u << 31);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_RESET_CMD, 0x3f9fu);
	vok = mi8_tpg_wait_set(h->vfe, MI8_TPG_VFE_IRQ_STATUS0, 1u << 31, 100000);
	say("mi8cam: tpg VFE0 reset %s irq=%#x/%#x\n", vok ? "acked" : "NOT_ACKED",
	    rd(h->vfe + MI8_TPG_VFE_IRQ_STATUS0), rd(h->vfe + MI8_TPG_VFE_IRQ_STATUS1));
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_IRQ_CLEAR0, ~0u);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_IRQ_CLEAR1, ~0u);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_IRQ_CMD, 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TOP_CLEAR, 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_IRQ_CMD, 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TOP_MASK, 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_IRQ_CMD, 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RST_STROBES, 0x1e);
	cok = mi8_tpg_wait_set(h->csid, MI8_TPG_CSID_TOP_STATUS, 1u, 100000);
	say("mi8cam: tpg CSID0 reset %s top=%#x\n", cok ? "done" : "NOT_DONE",
	    rd(h->csid + MI8_TPG_CSID_TOP_STATUS));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TOP_CLEAR, rd(h->csid + MI8_TPG_CSID_TOP_STATUS));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_IRQ_CMD, 1);
	if (!vok || !cok) {
		return EIO;
	}
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_IRQ_MASK0, ~0u);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_IRQ_MASK1, ~0u);
	for (i = 0; i < 3; i++) {
		mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_BUS_MASK(i), ~0u);
	}
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RX_MASK, ~0u);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI_MASK, ~0u);

	/* Write master 0, frame based RDI0 buffer of four slots. */
	mi8_tpg_mmio_wr(h->vfe, 0x226cu, (1u << 1) | (1u << 7));
	mi8_tpg_mmio_wr(h->vfe, 0x2080u, 0);
	mi8_tpg_mmio_wr(h->vfe, 0x200cu, 0xfffffu);
	mi8_tpg_mmio_wr(h->vfe, 0x211cu, 0);
	mi8_tpg_mmio_wr(h->vfe, 0x2084u, (1u << 24) - 1);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_WM(0x5c), 0xf);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_WM(0x1c), 0xff01);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_WM(0x20), 0);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_WM(0x24), 0);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_WM(0x28), 0xff01);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_WM(0x08), 1u | (1u << 1));
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_WM(0x14), iova);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_WM(0x58), MI8_TPG_FRAME);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_REG_UPDATE, 1u << 1);
	ru = mi8_tpg_wait_set(h->vfe, MI8_TPG_VFE_IRQ_STATUS0, 1u << 5, 20000);
	say("mi8cam: tpg WM0 IOVA readback=%#x frame_inc=%u RDI0 update=%s\n",
	    rd(h->vfe + MI8_TPG_VFE_WM(0x14)), rd(h->vfe + MI8_TPG_VFE_WM(0x58)),
	    ru ? "acked" : "NOT_ACKED");
	/*
	 * Bergamota's working run saw this register-update ack only after the
	 * start, not before it, and the IMAGE_ADDR readback is not a reliable
	 * echo of what the write master consumes.  Continue exactly as the
	 * reference does; frame-done and the SMMU FSR below are the real tests.
	 */

	/* CSID0 RDI0: payload-only RAW8, VC0, one-shot TPG of two frames. */
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x00),
	    1u | (1u << 1) | (1u << 2) | (0xfu << 12) | (0x2au << 16));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x04), 2);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x10), 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x0c), 0);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x18), 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x14), 0);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x28), 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x24), 0);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x30), 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x2c), 0);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x08), 0);
	v = rd(h->csid + MI8_TPG_CSID_RDI(0x00));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x00), v | (1u << 31));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RX_CFG0, 3u | (0x3210u << 4));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RX_CFG1, 1u | (1u << 6));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x08), 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TPG(0x04), (1u << 10) | (2u << 16));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TPG(0x08), 0x740u | (0x3ffu << 12));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TPG(0x0c), 0x12345678u);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TPG(0x10), MI8_TPG_H | (MI8_TPG_W << 16));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TPG(0x14), 0x2a);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TPG(0x18), 8u | (0xbeu << 4) | (1u << 16));
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TPG(0x40), 0);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TPG(0x44), 0);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TPG(0x00),
	    1u | (1u << 1) | (1u << 2) | (3u << 4) | (0x64u << 8) | (0xau << 20));
	return 0;
}

static bool
mi8_tpg_stream_down(struct mi8_tpg_hw *h)
{
	bool ok = true;
	unsigned i;

	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TPG(0x00), 0);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI(0x08), 0);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_WM(0x08), 0);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_REG_UPDATE, 1u << 1);
	delay(5000);
	say("mi8cam: tpg stop VFE irq=%#x/%#x viol=%#x bus=%#x/%#x/%#x CSID top=%#x rx=%#x rdi0=%#x\n",
	    rd(h->vfe + MI8_TPG_VFE_IRQ_STATUS0), rd(h->vfe + MI8_TPG_VFE_IRQ_STATUS1),
	    rd(h->vfe + MI8_TPG_VFE_VIOLATION), rd(h->vfe + MI8_TPG_VFE_BUS_STATUS(0)),
	    rd(h->vfe + MI8_TPG_VFE_BUS_STATUS(1)), rd(h->vfe + MI8_TPG_VFE_BUS_STATUS(2)),
	    rd(h->csid + MI8_TPG_CSID_TOP_STATUS), rd(h->csid + MI8_TPG_CSID_RX_STATUS),
	    rd(h->csid + MI8_TPG_CSID_RDI_STATUS));

	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_IRQ_MASK0, 1u << 31);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_RESET_CMD, 0x3f9fu);
	if (!mi8_tpg_wait_set(h->vfe, MI8_TPG_VFE_IRQ_STATUS0, 1u << 31, 100000)) {
		say("mi8cam: tpg VFE0 final reset NOT_ACKED irq=%#x\n",
		    rd(h->vfe + MI8_TPG_VFE_IRQ_STATUS0));
		ok = false;
	}
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_IRQ_CLEAR0, ~0u);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_IRQ_CLEAR1, ~0u);
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_IRQ_CMD, 1);
	for (i = 0; i < 3; i++) {
		mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_BUS_CLEAR(i), ~0u);
	}
	mi8_tpg_mmio_wr(h->vfe, MI8_TPG_VFE_BUS_CLEAR_ALL, 1);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RST_STROBES, 0x1e);
	if (!mi8_tpg_wait_set(h->csid, MI8_TPG_CSID_TOP_STATUS, 1u, 100000)) {
		say("mi8cam: tpg CSID0 final reset NOT_DONE top=%#x\n",
		    rd(h->csid + MI8_TPG_CSID_TOP_STATUS));
		ok = false;
	}
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RX_CLEAR, ~0u);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_RDI_CLEAR, ~0u);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_TOP_CLEAR, ~0u);
	mi8_tpg_mmio_wr(h->csid, MI8_TPG_CSID_IRQ_CMD, 1);
	return ok;
}

static void
mi8_tpg_scan(vm_offset_t buffer)
{
	const uint8_t *b = (const uint8_t *)buffer;

	memset(&mi8_tpg_last_summary, 0, sizeof(mi8_tpg_last_summary));
	for (unsigned slot = 0; slot < MI8_TPG_SLOTS; slot++) {
		const uint8_t *f = b + (size_t)slot * MI8_TPG_FRAME;
		uint32_t fnv = 2166136261u;
		uint32_t changed = 0;
		for (size_t i = 0; i < MI8_TPG_FRAME; i++) {
			if (f[i] != MI8_TPG_FILL) {
				changed++;
			}
			fnv = (fnv ^ f[i]) * 16777619u;
		}
		mi8_tpg_last_summary.changed[slot] = changed;
		mi8_tpg_last_summary.fnv[slot] = fnv;
		say("mi8cam: tpg slot=%u changed=%u/%u fnv=%#x\n", slot, changed,
		    MI8_TPG_FRAME, fnv);
		if (changed) {
			mi8_tpg_last_summary.wrote_data = true;
		}
	}
	if (mi8_tpg_last_summary.wrote_data) {
		unsigned slot = 0;
		while (slot < MI8_TPG_SLOTS && !mi8_tpg_last_summary.changed[slot]) slot++;
		if (slot < MI8_TPG_SLOTS) {
			const uint8_t *f = b + (size_t)slot * MI8_TPG_FRAME;
			static const unsigned cols[] = {
				640 / 16, 3 * 640 / 16, 5 * 640 / 16, 7 * 640 / 16,
				9 * 640 / 16, 11 * 640 / 16, 13 * 640 / 16, 15 * 640 / 16,
			};
			say("mi8cam: tpg first bytes %02x %02x %02x %02x %02x %02x %02x %02x\n",
			    f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7]);
			for (unsigned row = 0; row < 3; row++) {
				unsigned y = row == 0 ? 0 : row == 1 ? MI8_TPG_H / 2 : MI8_TPG_H - 1;
				const uint8_t *r = f + (size_t)y * MI8_TPG_W;
				say("mi8cam: tpg row=%u cols=%02x %02x %02x %02x %02x %02x %02x %02x\n",
				    y, r[cols[0]], r[cols[1]], r[cols[2]], r[cols[3]],
				    r[cols[4]], r[cols[5]], r[cols[6]], r[cols[7]]);
			}
		}
	}
}

static int
mi8_tpg_capture(void)
{
	struct mi8_tpg_smmu smmu;
	struct mi8_tpg_hw hw;
	struct mi8_tpg_fault fault;
	vm_offset_t buffer = 0;
	int error = 0, result;
	bool opened = false, clocks_attempted = false, stream_started = false;
	bool frame_done = false, stream_down_ok = true, data_ok, cleanup_failed = false;
	unsigned polls;
	size_t bytes = round_page(MI8_TPG_BYTES);

	memset(&mi8_tpg_last_summary, 0, sizeof(mi8_tpg_last_summary));
	memset(&smmu, 0, sizeof(smmu));
	smmu.safe = true;
	smmu.restored = true;
	say("mi8cam: tpg protocol 1 raw8 640x480 four slots; no sensor, no regulator write\n");
	if (kmem_alloc(kernel_map, &buffer, bytes, KMA_DATA | KMA_ZERO,
	    VM_KERN_MEMORY_IOKIT) != KERN_SUCCESS) {
		say("mi8cam: tpg no frame buffer memory\n");
		return ENOMEM;
	}
	memset((void *)buffer, MI8_TPG_FILL, bytes);
	mi8_tpg_cache_sync((const void *)buffer, bytes);

	result = mi8_tpg_hw_open(&hw);
	opened = true; /* partial maps are valid for hw_close */
	if (result) {
		error = result;
		goto out;
	}
	say("mi8cam: tpg frame buffer %u bytes va=%#llx\n", (unsigned)bytes,
	    (unsigned long long)buffer);

	result = mi8_tpg_smmu_setup(&smmu, buffer, (uint32_t)bytes);
	if (result) {
		error = result;
		goto out;
	}
	if (smmu.sids_written != MI8_TPG_SIDS) {
		error = EIO;
		goto out;
	}
	say("mi8cam: tpg smmu six streams routed to private bank=%d\n", smmu.bank);

	result = mi8_tpg_clocks_up(&hw);
	clocks_attempted = true;
	if (result) {
		error = result;
		goto out;
	}
	result = mi8_tpg_stream_up(&hw, MI8_TPG_SMMU_32BIT_IOVA);
	if (result) {
		stream_started = true; /* may have enabled the write master */
		error = result;
		goto out;
	}
	stream_started = true;

	for (polls = 0; polls < 20000; polls++) {
		if (rd(hw.vfe + MI8_TPG_VFE_BUS_STATUS(1)) & 1u) {
			frame_done = true;
			break;
		}
		delay(100);
	}
	mi8_tpg_last_summary.frame_done = frame_done;
	say("mi8cam: tpg WM0 %s after polls=%u (%u us)\n",
	    frame_done ? "BUF_DONE" : "NO_BUF_DONE", polls, polls * 100u);
	mi8_tpg_smmu_fault_read(&smmu, &fault);
	say("mi8cam: tpg SMMU fsr=%#x far=%#llx gfsr=%#x stream=%#x\n",
	    fault.fsr, (unsigned long long)fault.far, fault.gfsr, fault.sgfsynr1);
	if ((fault.fsr & ~MI8_TPG_SMMU_FSR_IDLE) != 0 || fault.gfsr != 0) {
		error = EIO;
	}

out:
	if (stream_started) {
		stream_down_ok = mi8_tpg_stream_down(&hw);
	}
	if (opened && clocks_attempted) {
		if (!mi8_tpg_clocks_down(&hw)) {
			cleanup_failed = true;
		}
	}
	if (smmu.lock_held || smmu.mapped) {
		if (mi8_tpg_smmu_stop(&smmu) != 0) {
			cleanup_failed = true;
		}
	} else if (smmu.stopped && !smmu.safe) {
		cleanup_failed = true;
	}
	if (!smmu.safe || smmu.retained) {
		cleanup_failed = true;
	}
	if (opened) {
		mi8_tpg_hw_close(&hw);
	}
	if (error == 0 && smmu.stopped && smmu.safe) {
		mi8_tpg_cache_sync((const void *)buffer, bytes);
		mi8_tpg_scan(buffer);
	}
	mi8_tpg_last_summary.frame_done = frame_done;
	if (!frame_done && error == 0) error = ETIMEDOUT;
	data_ok = mi8_tpg_last_summary.wrote_data;
	if (!data_ok && error == 0) error = EIO;
	if (!stream_down_ok || cleanup_failed || smmu.retained) error = EIO;
	result = error;
	if (!smmu.retained) {
		kmem_free(kernel_map, buffer, bytes);
	} else {
		say("mi8cam: tpg retaining frame buffer and tables after unconfirmed SMMU teardown\n");
	}
	say("mi8cam: tpg result=%d frame_done=%u data=%u slot_changed=%u/%u/%u/%u unsafe=%u restored=%u\n",
	    result, frame_done, data_ok, mi8_tpg_last_summary.changed[0],
	    mi8_tpg_last_summary.changed[1], mi8_tpg_last_summary.changed[2],
	    mi8_tpg_last_summary.changed[3], smmu.retained,
	    (smmu.stopped && smmu.safe && smmu.restored) ? 1u : 0u);
	return result;
}

#endif /* MI8_CAMERA_TPG_INCLUDED */
