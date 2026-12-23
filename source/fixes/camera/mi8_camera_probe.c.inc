#ifndef MI8_CAMERA_HOST_TEST
#include <kern/sched_prim.h>
#endif
static uint32_t mi8_cam_start_delay_ms, mi8_cam_checkpoint_ms;
static bool mi8_cam_power_transaction;
static void
mi8_cam_observe_wait(uint32_t ms)
{
 if (!ms) return;
 assert_wait_timeout((event_t)&mi8_cam_checkpoint_ms, THREAD_UNINT, ms, NSEC_PER_MSEC);
 thread_block(THREAD_CONTINUE_NULL);
}
static void
mi8_cam_checkpoint(const char *name)
{
 uint32_t pause = mi8_cam_power_transaction ? 0 : mi8_cam_checkpoint_ms;
 say("mi8cam: checkpoint=%s pause_ms=%u\n", name, pause);
 mi8_cam_observe_wait(pause);
}

/* Camera identification only. Board resources: Dipper MP 0x37 Linux DT.
 * Power sequencing follows pinned Pixel 3a IMX363; clock registers retain SDM845 resources. No mode/stream writes. */
struct mi8_cam_pin {
	vm_offset_t page, reg;
	uint32_t config, output;
};

#define MI8_CAM_TLMM_SOUTH 0x03d00000ul
#define MI8_CAM_TLMM_NORTH 0x03900000ul
#define MI8_CAM_TLMM_EAST 0x03500000ul
#define MI8_CAM_PIN_STRIDE 0x1000ul

static bool
mi8_cam_pin_open(struct mi8_cam_pin *pin, vm_offset_t address)
{
	vm_offset_t base = address & ~(vm_offset_t)(PAGE_SIZE - 1);
	pin->page = ml_io_map_unmappable(base, PAGE_SIZE, VM_WIMG_IO);
	if (!pin->page) {
		return false;
	}
	pin->reg = pin->page + address - base;
	pin->config = rd(pin->reg);
	pin->output = rd(pin->reg + 4) & 2;
	return true;
}

static bool
mi8_cam_pin_close(const struct mi8_cam_pin *pin, bool restore)
{
	bool ok = true;
	if (pin->page) {
		if (restore) {
			wr(pin->reg + 4, pin->output);
			wr(pin->reg, pin->config);
			settle();
			ok = rd(pin->reg) == pin->config && (rd(pin->reg + 4) & 2u) == pin->output;
		}
		ml_io_unmap(pin->page, PAGE_SIZE);
	}
	return ok;
}

static void
mi8_cam_line(const struct mi8_cam_pin *pin, bool release)
{
	/* OE is off for high, with the pull-up used by the stock CCI pinctrl. */
	wr(pin->reg, release ? 3u : 3u | (1u << 9));
	settle();
	delay(5);
}

static bool
mi8_cam_line_high(const struct mi8_cam_pin *pin)
{
	return (rd(pin->reg + 4) & 1u) != 0;
}

static bool
mi8_cam_scl_high(const struct mi8_cam_pin *scl)
{
	mi8_cam_line(scl, true);
	for (unsigned attempt = 0; attempt < 20; attempt++) {
		if (mi8_cam_line_high(scl)) {
			return true;
		}
		delay(5);
	}
	return false;
}

static bool
mi8_cam_start(const struct mi8_cam_pin *sda, const struct mi8_cam_pin *scl)
{
	mi8_cam_line(sda, true);
	if (!mi8_cam_scl_high(scl) || !mi8_cam_line_high(sda)) {
		return false;
	}
	mi8_cam_line(sda, false);
	mi8_cam_line(scl, false);
	return true;
}

static bool
mi8_cam_bit(const struct mi8_cam_pin *sda, const struct mi8_cam_pin *scl,
    bool release, bool *value)
{
	mi8_cam_line(sda, release);
	if (!mi8_cam_scl_high(scl)) {
		return false;
	}
	*value = mi8_cam_line_high(sda);
	mi8_cam_line(scl, false);
	return true;
}

static bool
mi8_cam_send(const struct mi8_cam_pin *sda, const struct mi8_cam_pin *scl, uint8_t byte)
{
	bool value;
	for (unsigned bit = 0x80; bit != 0; bit >>= 1) {
		bool release = (byte & bit) != 0;
		if (!mi8_cam_bit(sda, scl, release, &value) || value != release) {
			return false;
		}
	}
	return mi8_cam_bit(sda, scl, true, &value) && !value;
}

static bool
mi8_cam_receive(const struct mi8_cam_pin *sda, const struct mi8_cam_pin *scl,
    uint8_t *bytes, size_t length)
{
	bool value;
	for (size_t index = 0; index < length; index++) {
		uint8_t byte = 0;
		for (unsigned bit = 0; bit < 8; bit++) {
			if (!mi8_cam_bit(sda, scl, true, &value)) {
				return false;
			}
			byte = (uint8_t)((byte << 1) | value);
		}
		bytes[index] = byte;
		if (!mi8_cam_bit(sda, scl, index + 1 == length, &value)) {
			return false;
		}
	}
	return true;
}

static bool
mi8_cam_read(const struct mi8_cam_pin *sda, const struct mi8_cam_pin *scl,
    uint8_t address, uint16_t reg, uint8_t *bytes, size_t length)
{
	const char *phase = "bus idle";
	bool complete = false;
	if (!mi8_cam_start(sda, scl)) goto failed;
	phase = "slave write ACK";
	if (!mi8_cam_send(sda, scl, address << 1)) goto stop;
	phase = "register high ACK";
	if (!mi8_cam_send(sda, scl, reg >> 8)) goto stop;
	phase = "register low ACK";
	if (!mi8_cam_send(sda, scl, reg & 0xff)) goto stop;
	phase = "repeated START";
	if (!mi8_cam_start(sda, scl)) goto stop;
	phase = "slave read ACK";
	if (!mi8_cam_send(sda, scl, (address << 1) | 1)) goto stop;
	phase = "read bytes";
	complete = mi8_cam_receive(sda, scl, bytes, length);
stop:
	mi8_cam_line(scl, false);
	mi8_cam_line(sda, false);
	bool stop = mi8_cam_scl_high(scl);
	mi8_cam_line(sda, true);
	if (complete && stop) return true;
failed:
	say("mi8cam: I2C addr=%#x reg=%#x phase=%s SDA=%u SCL=%u\n",
	    address, reg, phase, (unsigned)mi8_cam_line_high(sda), (unsigned)mi8_cam_line_high(scl));
	return false;
}

/* Dipper MP 0x37 rear sensor identification. No capture or sensor mode writes. */
#define MI8_CAM_NORTH        0x03900000ul
#define MI8_CAM_CAMCC        0x0ad00000ul
#define MI8_CAM_CAMCC_SIZE   0x10000ul
#define MI8_CAM_GDSC         0xb134
#define MI8_CAM_PLL2         0x2000
#define MI8_CAM_MCLK0        0x4004
#define MI8_CAM_MCLK0_BRANCH 0x401c

static bool
mi8_cam_wait(vm_offset_t reg, uint32_t mask, uint32_t wanted)
{
	for (unsigned attempt = 0; attempt < 200; attempt++) {
		if ((rd(reg) & mask) == wanted) {
			return true;
		}
		delay(10);
	}
	return false;
}

struct mi8_cam_clock {
	vm_offset_t gcc_page;
	bool own_axi, own_xo;
	vm_offset_t base;
	uint32_t gdsc, pll_mode, pll_l, pll_user, pll_opmode, pll_frac;
	uint32_t rcg_cfg, rcg_m, rcg_n, rcg_d, branch;
	bool domain_changed, pll_changed, rcg_changed, branch_changed;
};

static bool
mi8_cam_clock_start(struct mi8_cam_clock *c)
{
	c->base = ml_io_map_unmappable(MI8_CAM_CAMCC, MI8_CAM_CAMCC_SIZE, VM_WIMG_IO);
	if (!c->base) {
		return false;
	}

	/* SDM845 GCC camera XO/AXI, not the camera module GPIOs of fajita. */
	c->gcc_page = ml_io_map_unmappable(0x108000ul, 0x4000, VM_WIMG_IO);
	if (!c->gcc_page) return false;
	vm_offset_t xo = c->gcc_page + 0x302c, axi = c->gcc_page + 0x3020;
	c->own_xo = !(rd(xo) & 1u);
	if (c->own_xo) { wr(xo, rd(xo) | 1u); settle(); }
	if (!mi8_cam_wait(xo, 1u << 31, 0)) {
		say("mi8cam: XO did not start %#x\n", rd(xo));
		return false;
	}
	c->own_axi = !(rd(axi) & 1u);
	if (c->own_axi) { wr(axi, rd(axi) | 1u); settle(); }
	say("mi8cam: XO=%#x AXI=%#x\n", rd(xo), rd(axi));
	c->gdsc = rd(c->base + MI8_CAM_GDSC);
	uint32_t before = rd(c->base + MI8_CAM_GDSC + 4);
	c->domain_changed = (c->gdsc & 1u) != 0;
	if (c->domain_changed) {
		wr(c->base + MI8_CAM_GDSC, c->gdsc & ~1u);
		settle();
	}
	bool powered = mi8_cam_wait(c->base + MI8_CAM_GDSC + 4, 1u << 16, 1u << 16) ||
	    mi8_cam_wait(c->base + MI8_CAM_GDSC, 1u << 31, 1u << 31);
	say("mi8cam: TITAN_TOP control=%#x->%#x cfg=%#x->%#x ready=%u\n", c->gdsc,
	    rd(c->base + MI8_CAM_GDSC), before, rd(c->base + MI8_CAM_GDSC + 4), (unsigned)powered);
	if (!powered) return false;
	vm_offset_t pll = c->base + MI8_CAM_PLL2;
	vm_offset_t rcg = c->base + MI8_CAM_MCLK0;
	c->branch = rd(c->base + MI8_CAM_MCLK0_BRANCH);
	c->pll_mode = rd(pll);
	c->pll_opmode = rd(pll + 0x2c);
	if ((c->branch & 1u) || (c->pll_mode & ((1u << 20) | 1u)) || c->pll_opmode != 0 || (rd(rcg) & 1u)) {
		say("mi8cam: MCLK0 or CAM PLL2 already active; no clock reconfiguration\n");
		return false;
	}
	c->pll_l = rd(pll + 4);
	c->pll_user = rd(pll + 0xc);
	c->pll_frac = rd(pll + 0x38);
	c->pll_changed = true;
	/* 19.2 MHz * 50 / 2 = 480 MHz on PLL2's even output. */
	wr(pll + 4, 50);
	wr(pll + 0x38, 0);
	wr(pll + 0xc, (c->pll_user & ~0xf07u) | 0x100u);
	wr(pll, c->pll_mode | (1u << 23) | (1u << 2));
	wr(pll + 0x2c, 1);
	settle();
	if (!mi8_cam_wait(pll, 1u << 31, 1u << 31)) {
		say("mi8cam: CAM PLL2 did not lock\n");
		return false;
	}
	wr(pll + 0xc, rd(pll + 0xc) | 3u);
	wr(pll, rd(pll) | 1u);
	c->rcg_cfg = rd(rcg + 4);
	c->rcg_m = rd(rcg + 8);
	c->rcg_n = rd(rcg + 0xc);
	c->rcg_d = rd(rcg + 0x10);
	c->rcg_changed = true;
	/* Select PLL2 even, divider 10, and dual-edge M/N = 1/2. */
	wr(rcg + 8, 1);
	wr(rcg + 0xc, 0xfe);
	wr(rcg + 0x10, 0xfd);
	wr(rcg + 4, (c->rcg_cfg & ~0x373fu) | 0x2113u);
	wr(rcg, rd(rcg) | 1u);
	settle();
	if (!mi8_cam_wait(rcg, 1u, 0)) {
		say("mi8cam: MCLK0 rate update timed out\n");
		return false;
	}
	c->branch_changed = true;
	wr(c->base + MI8_CAM_MCLK0_BRANCH, c->branch | 1u);
	settle();
	return mi8_cam_wait(c->base + MI8_CAM_MCLK0_BRANCH, 1u << 31, 0);
}

static bool
mi8_cam_clock_stop(const struct mi8_cam_clock *c)
{
	bool restored = true;
	if (!c->base) {
		return true;
	}
	vm_offset_t pll = c->base + MI8_CAM_PLL2;
	vm_offset_t rcg = c->base + MI8_CAM_MCLK0;
	if (c->branch_changed) {
		wr(c->base + MI8_CAM_MCLK0_BRANCH, c->branch);
	}
	if (c->rcg_changed) {
		wr(rcg + 4, c->rcg_cfg);
		wr(rcg + 8, c->rcg_m);
		wr(rcg + 0xc, c->rcg_n);
		wr(rcg + 0x10, c->rcg_d);
		wr(rcg, rd(rcg) | 1u);
		if (!mi8_cam_wait(rcg, 1u, 0)) {
			restored = false;
			say("mi8cam: MCLK0 restore timed out\n");
		}
	}
	if (c->pll_changed) {
		wr(pll, rd(pll) & ~1u);
		wr(pll + 0x2c, c->pll_opmode);
		wr(pll + 4, c->pll_l);
		wr(pll + 0xc, c->pll_user);
		wr(pll + 0x38, c->pll_frac);
		wr(pll, c->pll_mode);
	}
	if (c->domain_changed) {
		wr(c->base + MI8_CAM_GDSC, c->gdsc);
	}
	settle();
	if (c->gcc_page) {
		bool down = !c->domain_changed || mi8_cam_wait(c->base + MI8_CAM_GDSC + 4, 1u << 15, 1u << 15)
		    || mi8_cam_wait(c->base + MI8_CAM_GDSC, 1u << 31, 0);
		restored = restored && down;
		if (down && c->own_axi) wr(c->gcc_page + 0x3020, rd(c->gcc_page + 0x3020) & ~1u);
		if (down && c->own_xo) wr(c->gcc_page + 0x302c, rd(c->gcc_page + 0x302c) & ~1u);
		settle();
		say("mi8cam: parent clock restore=%u\n", (unsigned)down);
		ml_io_unmap(c->gcc_page, 0x4000);
	}
	ml_io_unmap(c->base, MI8_CAM_CAMCC_SIZE);
	return restored;
}

static bool
mi8_cam_output(const struct mi8_cam_pin *pin, bool high)
{
	wr(pin->reg + 4, high ? 2 : 0);
	wr(pin->reg, 1u << 9);
	settle();
	return (rd(pin->reg) & 0x23cu) == (1u << 9) &&
	    (rd(pin->reg + 4) & 2u) == (high ? 2u : 0u);
}

struct mi8_cam_pmic {
	vm_offset_t read_page, write_page, read_port, write_port;
	uint8_t saved[6];
	unsigned changed;
};

static const uint8_t mi8_cam_pmic_regs[] = { 0x41, 0x42, 0x45, 0x44, 0x40, 0x46 };

static bool
mi8_cam_spmi(vm_offset_t port, uint8_t reg, uint8_t *byte, bool write)
{
	redwood_spmi_lock();
	if (write) {
		wr(port + 0x10, *byte);
	}
	wr(port, (write ? 0u : 1u << 27) | (uint32_t)reg << 4);
	settle();
	bool ok = mi8_cam_wait(port + 8, 1u, 1u) && (rd(port + 8) & 0xfu) == 1u;
	if (ok && !write) {
		*byte = rd(port + 0x18) & 0xffu;
	}
	redwood_spmi_unlock();
	return ok;
}

static bool
mi8_cam_pmic_open_gpio(struct mi8_cam_pmic *pmic, unsigned gpio)
{
	struct mi8_cam_pin core = {0}, config = {0};
	int channel = -1;
	if (mi8_cam_pin_open(&core, 0x0c440000ul) && mi8_cam_pin_open(&config, 0x0c40a000ul)) {
		unsigned channels = rd(core.reg + 4) & 0x7ffu;
		for (unsigned i = 0; rd(core.reg) == 0x50000000u && i < channels && i < 512; i++) {
			uint32_t map = rd(core.reg + 0x900 + i * 4);
			/* PM8998 SID 0, GPIO peripherals start at 0xc0. */
			if (((map >> 8) & 0xfffu) == 0xc0u + gpio - 1u) {
				unsigned owner = rd(config.reg + 0x700 + i * 4) & 7u;
				say("mi8cam: PM8998 GPIO%u channel=%u owner=%u\n", gpio, i, owner);
				if (owner == 0) {
					channel = (int)i;
					break;
				}
			}
		}
	}
	mi8_cam_pin_close(&config, false);
	mi8_cam_pin_close(&core, false);
	if (channel < 0) {
		return false;
	}
	vm_offset_t reader = 0x0e600000ul + 0x80ul * (unsigned)channel;
	pmic->read_page = ml_io_map_unmappable(reader & ~(vm_offset_t)(PAGE_SIZE - 1), PAGE_SIZE, VM_WIMG_IO);
	pmic->write_page = ml_io_map_unmappable(0x0c600000ul + 0x10000ul * (unsigned)channel, PAGE_SIZE, VM_WIMG_IO);
	if (!pmic->read_page || !pmic->write_page) {
		say("mi8cam: PM8998 GPIO11 channel mapping failed\n");
		return false;
	}
	pmic->read_port = pmic->read_page + (reader & (PAGE_SIZE - 1));
	pmic->write_port = pmic->write_page;
	uint8_t type = 0, subtype = 0;
	bool readable = mi8_cam_spmi(pmic->read_port, 4, &type, false) &&
	    mi8_cam_spmi(pmic->read_port, 5, &subtype, false);
	say("mi8cam: PM8998 GPIO%u type=%#x subtype=%#x\n", gpio, type, subtype);
	if (!readable || type != 0x10 || (subtype != 0x10 && subtype != 0x11)) {
		return false;
	}
	for (unsigned i = 0; i < sizeof(mi8_cam_pmic_regs); i++) {
		if (!mi8_cam_spmi(pmic->read_port, mi8_cam_pmic_regs[i], &pmic->saved[i], false)) {
			say("mi8cam: PM8998 GPIO11 read failed at %#x\n", mi8_cam_pmic_regs[i]);
			return false;
		}
	}
	return true;
}

static bool
mi8_cam_pmic_open(struct mi8_cam_pmic *pmic)
{
	return mi8_cam_pmic_open_gpio(pmic, 11);
}

static bool
mi8_cam_pmic_enable(struct mi8_cam_pmic *pmic)
{
	/* Linux pinctrl-spmi-gpio: LV/MV GPIO, CMOS, medium drive (2),
	 * no pull, VPH source 0, GPIO source high and digital output mode. */
	uint8_t values[] = { pmic->saved[0] & ~7u, (pmic->saved[1] & ~7u) | 5u,
		(pmic->saved[2] & ~0x33u) | 2u, 0x80u,
		(pmic->saved[4] & ~3u) | 1u, pmic->saved[5] | 0x80u };
	for (unsigned i = 0; i < sizeof(values); i++) {
		uint8_t actual;
		pmic->changed = i + 1;
		if (!mi8_cam_spmi(pmic->write_port, mi8_cam_pmic_regs[i], &values[i], true) ||
		    !mi8_cam_spmi(pmic->read_port, mi8_cam_pmic_regs[i], &actual, false) || actual != values[i]) {
			return false;
		}
	}
	return true;
}

static bool
mi8_cam_pmic_close(struct mi8_cam_pmic *pmic)
{
	bool restored = true;
	while (pmic->changed) {
		unsigned i = --pmic->changed;
		if (!mi8_cam_spmi(pmic->write_port, mi8_cam_pmic_regs[i], &pmic->saved[i], true)) {
			restored = false;
			say("mi8cam: PM8998 GPIO11 restore failed at %#x\n", mi8_cam_pmic_regs[i]);
		}
	}
	if (pmic->write_page) {
		ml_io_unmap(pmic->write_page, PAGE_SIZE);
	}
	if (pmic->read_page) {
		ml_io_unmap(pmic->read_page, PAGE_SIZE);
	}
	return restored;
}


struct mi8_cam_rail {
 const char *name;
 uint16_t peripheral;
 uint32_t address, mv, mode;
 bool requested;
};

static bool
mi8_cam_peek(uint16_t peripheral, uint8_t reg, uint8_t *byte)
{
 struct mi8_cam_pin core = {0}, reader = {0};
 int channel = -1;
 bool ok = false;
 if (!mi8_cam_pin_open(&core, 0x0c440000ul)) goto out;
 if (rd(core.reg) != 0x50000000u) goto out;
 unsigned count = rd(core.reg + 4) & 0x7ffu;
 for (unsigned i = 0; i < count && i < 512; i++) {
  if (((rd(core.reg + 0x900 + i * 4) >> 8) & 0xfffu) == peripheral) {
   channel = (int)i; break;
  }
 }
 if (channel < 0 || !mi8_cam_pin_open(&reader, 0x0e600000ul + (unsigned)channel * 0x80ul)) goto out;
 ok = mi8_cam_spmi(reader.reg, reg, byte, false);
out:
 mi8_cam_pin_close(&reader, false);
 mi8_cam_pin_close(&core, false);
 return ok;
}

static bool
mi8_cam_rail_get(struct mi8_cam_rail *rail)
{
 uint8_t status, enable;
 say("mi8cam: rail=%s pending status query\n", rail->name);
 mi8_cam_checkpoint("rail-status-read");
 if (!mi8_cam_peek(rail->peripheral, 8, &status) ||
     !mi8_cam_peek(rail->peripheral, 0x46, &enable)) {
  say("mi8cam: rail=%s unreadable; not voted blind\n", rail->name);
  return false;
 }
 say("mi8cam: rail=%s ready=%u enabled=%u\n", rail->name, !!(status & 0x80), !!(enable & 0x80));
 if (status & 0x80) return true;
 if (enable & 0x80) return false; /* somebody else's enabled, unready rail */
 if (rail_position(rail->name, 0, &rail->address, false) < 0 || !rail->address) return false;
 mi8_cam_checkpoint("rail-enable-vote");
 rail->requested = true; /* even a late completion needs its enable vote released */
 if (rail->mv && !rpmh_write(rail->name, rail->address, rail->mv)) return false;
 if (rail->mode && !rpmh_write(rail->name, rail->address + 8, rail->mode)) return false;
 if (!rpmh_write(rail->name, rail->address + 4, 1)) return false;
 for (unsigned i = 0; i < 20; i++) {
  if (!mi8_cam_peek(rail->peripheral, 8, &status)) return false;
  if (status & 0x80) return true;
  delay(1000);
 }
 return false;
}

static bool
mi8_cam_rail_put(struct mi8_cam_rail *rail)
{
 if (!rail->requested) return true;
 /* Bergamota 3081: the OLED's VANA rail L22 is voted on once and left on.
  * Releasing it after each probe made the next warm run fail to come up. */
 if (!strcmp(rail->name, "ldoa22")) return true;
 if (!rpmh_write(rail->name, rail->address + 4, 0)) {
  say("mi8cam: rail=%s release failed\n", rail->name);
  return false;
 }
 rail->requested = false;
 return true;
}

static int
mi8_cam_eeprom(void)
{
 struct mi8_cam_pin p[3] = {{0}};
  const vm_offset_t pins[] = {MI8_CAM_TLMM_SOUTH + 17 * MI8_CAM_PIN_STRIDE,
     MI8_CAM_TLMM_SOUTH + 18 * MI8_CAM_PIN_STRIDE, MI8_CAM_TLMM_EAST + 75 * MI8_CAM_PIN_STRIDE};
 bool changed = false;
 uint8_t bytes[64];
 int error = EIO;
 /* Both packed V1.1 EEPROMDriverData records (Semco and Liteon) reference
  * powerSetting { SENSOR_VIO=3, config_val=0, delay_ms=0 } for up AND down.
  * A regulator config_val of zero is not an output-low request: Halium enables
  * cam_vio on power-up and disables its acquired reference on power-down.
  * MP v2.1 maps that regulator to active-high GPIO75. GPIO75 is in TLMM EAST
  * (0x03500000 from Bergamota-fix 3075; writing it through NORTH resets the phone).
  * No EEPROM MCLK/reset/VANA/VDIG sequence is present in either module.
  */
 /* MP v2.1 inherits camera_viodd_ldo (GPIO75), not base-board LVS1. */
 say("mi8cam: eeprom supply=GPIO75 external regulator; no LVS1 request\n");
 for (unsigned i = 0; i < 3; i++) {
  say("mi8cam: eeprom map pin index=%u\n", i);
  mi8_cam_checkpoint("eeprom-pin-map");
  if (!mi8_cam_pin_open(&p[i], pins[i]) || (p[i].config & (i < 2 ? 0x23cu : 0x3cu))) goto out;
 }
  say("mi8cam: eeprom profile=vendor-v11 VIO=0 delay_ms=0 up/down GPIO75=EAST\n");
 mi8_cam_checkpoint("eeprom-power-transaction-begin");
 /* Diagnostic pauses belong before power acquisition, never between the
  * vendor's zero-delay VIO step, bus access and resource restoration. */
 mi8_cam_power_transaction = true;
 changed = true; /* include partial/failed writes in rollback */
 mi8_cam_checkpoint("eeprom-gpio75-enable");
 if (!mi8_cam_output(&p[2], true)) goto out;
 mi8_cam_checkpoint("eeprom-i2c-read");
 wr(p[0].reg + 4, 0); wr(p[1].reg + 4, 0);
 if (!mi8_cam_read(&p[0], &p[1], 0x50, 0, bytes, sizeof(bytes))) goto out;
 if (!mi8_cam_line_high(&p[0]) || !mi8_cam_line_high(&p[1])) goto out;
 uint32_t fingerprint = 2166136261u;
 for (unsigned i = 0; i < sizeof(bytes); i++) fingerprint = (fingerprint ^ bytes[i]) * 16777619u;
 say("mi8cam: eeprom bytes=%u fingerprint=%#x\n", (unsigned)sizeof(bytes), fingerprint);
 error = 0;
out:
 for (unsigned i = 3; i-- > 0;) if (!mi8_cam_pin_close(&p[i], changed)) error = EIO;
 mi8_cam_power_transaction = false;
 return error;
}

static int
mi8_imx363_read_id(void)
{
	static const vm_offset_t pins[] = {
		MI8_CAM_TLMM_SOUTH + 17 * MI8_CAM_PIN_STRIDE, MI8_CAM_TLMM_SOUTH + 18 * MI8_CAM_PIN_STRIDE,
		MI8_CAM_NORTH + 119 * MI8_CAM_PIN_STRIDE, MI8_CAM_TLMM_SOUTH + 13 * MI8_CAM_PIN_STRIDE,
		MI8_CAM_TLMM_SOUTH + 12 * MI8_CAM_PIN_STRIDE, MI8_CAM_TLMM_SOUTH + 40 * MI8_CAM_PIN_STRIDE,
		MI8_CAM_TLMM_EAST + 75 * MI8_CAM_PIN_STRIDE, MI8_CAM_NORTH + 99 * MI8_CAM_PIN_STRIDE,
	};
	enum { SDA, SCL, RESET, MCLK, VANA, CUSTOM, VIO, VDIG, COUNT };
	struct mi8_cam_pin p[COUNT] = {{0}};
	bool changed[COUNT] = {0};
	struct mi8_cam_clock clock = {0};
	struct mi8_cam_pmic pmic = {0};
	int error = EIO;
	struct mi8_cam_rail bob = { .name = "bobb1", .peripheral = 0x3a0, .mv = 3312, .mode = 2 };
	struct mi8_cam_rail l22 = { .name = "ldoa22", .peripheral = 0x155, .mv = 2864, .mode = 7 };
	say("mi8cam: stage=pins GPIO75=EAST CCI0=17/18 MCLK0=13 reset=119\n");
	for (unsigned i = 0; i < COUNT; i++) {
		if (!mi8_cam_pin_open(&p[i], pins[i]) || (p[i].config & (i <= SCL ? 0x23cu : 0x3cu))) {
			say("mi8cam: IMX363 pin %u unavailable or busy\n", i);
			goto out;
		}
	}
	mi8_cam_checkpoint("id-pmic-gpio11-open");
	if (!mi8_cam_pmic_open(&pmic)) {
		say("mi8cam: IMX363 supply resources unavailable\n");
		goto out;
	}
	say("mi8cam: stage=supplies L22=2864mV GPIO11=LV/MV\n");
	changed[RESET] = true;
	if (!mi8_cam_output(&p[RESET], false)) {
		say("mi8cam: IMX363 reset or 24 MHz MCLK setup failed\n");
		goto out;
	}
	/* Pixel 3a IMX363: supplies -> deassert reset -> MCLK.
	 * Retain Dipper GPIO/PMIC resources and its stock timing minima. */
	say("mi8cam: phase=pixel3a-supplies-first\n");
	mi8_cam_checkpoint("id-power-transaction-begin");
	mi8_cam_power_transaction = true;
	if (!mi8_cam_rail_get(&l22) || !mi8_cam_rail_get(&bob)) goto out;
	static const unsigned supply_order[] = {VANA, CUSTOM, VIO, VDIG};
	for (unsigned rail = 0; rail < 4; rail++) {
		unsigned i = supply_order[rail];
		changed[i] = true;
		say("mi8cam: id supply pin index=%u\n", i);
		say("mi8cam: checkpoint=id-supply-pin-enable no added delay\n");
		if (!mi8_cam_output(&p[i], true)) {
			say("mi8cam: IMX363 supply pin %u failed\n", i);
			goto out;
		}
		delay(1000);
	}
	say("mi8cam: checkpoint=id-pmic-gpio11-enable no added delay\n");
	if (!mi8_cam_pmic_enable(&pmic)) {
		say("mi8cam: GPIO11 failed\n");
		goto out;
	}
	delay(1000);
	delay_for_interval(10, NSEC_PER_MSEC);
	say("mi8cam: stage=reset-release\n");
	say("mi8cam: checkpoint=id-reset-release no added delay\n");
	if (!mi8_cam_output(&p[RESET], true)) {
		say("mi8cam: IMX363 PM8998 GPIO11 or reset release failed\n");
		goto out;
	}
	delay_for_interval(12, NSEC_PER_MSEC); /* Dipper stock reset delay */
	say("mi8cam: checkpoint=id-mclk-start no added delay\n");
	if (!mi8_cam_clock_start(&clock)) goto out;
	changed[MCLK] = true;
	wr(p[MCLK].reg, (1u << 6) | (1u << 2));
	settle();
	if ((rd(p[MCLK].reg) & 0x1fcu) != 0x44u) goto out;
	delay_for_interval(10, NSEC_PER_MSEC); /* Dipper stock MCLK delay */
	changed[SDA] = changed[SCL] = true;
	wr(p[SDA].reg + 4, 0);
	wr(p[SCL].reg + 4, 0);
	say("mi8cam: checkpoint=id-powered-i2c no added delay\n");
	uint8_t eeprom[64];
	bool eeprom_ok = mi8_cam_read(&p[SDA], &p[SCL], 0x50, 0, eeprom, sizeof(eeprom));
	say("mi8cam: CCI0 EEPROM ack=%d VIO=%u reset=%u SDA=%u SCL=%u\n",
	    eeprom_ok, rd(p[VIO].reg+4)&1u,rd(p[RESET].reg+4)&1u,
	    rd(p[SDA].reg+4)&1u,rd(p[SCL].reg+4)&1u);
	if (!eeprom_ok) goto out; /* First failed bus comparison stops identification. */
	uint32_t fingerprint = 2166136261u;
	for (unsigned i = 0; i < sizeof(eeprom); i++) {
		fingerprint = (fingerprint ^ eeprom[i]) * 16777619u;
	}
	say("mi8cam: eeprom bytes=%u fingerprint=%#x\n", (unsigned)sizeof(eeprom), fingerprint);
	static const uint8_t addresses[] = { 0x1a, 0x10 };
	for (unsigned i = 0; i < sizeof(addresses); i++) {
		uint8_t chip[2];
		if (mi8_cam_read(&p[SDA], &p[SCL], addresses[i], 0x0016, chip, sizeof(chip))) {
			unsigned id = (unsigned)chip[0] << 8 | chip[1];
			say("mi8cam: IMX363 address=%#x id=%#06x\n", addresses[i], id);
			if (id == 0x0363) {
				error = 0;
				break;
			}
		} else {
			say("mi8cam: IMX363 address=%#x no readable chip ID\n", addresses[i]);
		}
	}
out:
	say("mi8cam: stage=restore\n");
	/* Pixel power_off: stop MCLK, assert reset, then release supplies. */
	if (!mi8_cam_pin_close(&p[MCLK], changed[MCLK])) error = EIO;
	if (!mi8_cam_clock_stop(&clock)) error = EIO;
	if (changed[RESET] && !mi8_cam_output(&p[RESET], false)) error = EIO;
	if (!mi8_cam_pmic_close(&pmic)) error = EIO;
	for (unsigned rail = 4; rail-- > 0;) {
		unsigned i = supply_order[rail];
		if (!mi8_cam_pin_close(&p[i], changed[i])) error = EIO;
	}
	if (!mi8_cam_rail_put(&bob)) error = EIO;
	if (!mi8_cam_rail_put(&l22)) error = EIO;
	if (!mi8_cam_pin_close(&p[SCL], changed[SCL])) error = EIO;
	if (!mi8_cam_pin_close(&p[SDA], changed[SDA])) error = EIO;
	if (!mi8_cam_pin_close(&p[RESET], changed[RESET])) error = EIO;
	mi8_cam_power_transaction = false;
	say("mi8cam: IMX363 identification probe finished result=%d\n", error);
	return error;
}

#ifndef MI8_CAMERA_HOST_TEST
static int mi8_raw_capture(void);
static int mi8_raw_continuous_capture(void);
static int mi8_raw_dev_make(void);
#endif

static void
mi8_camera_staged_thread(void *arg, __unused wait_result_t result)
{
 unsigned stage = (unsigned)(uintptr_t)arg;
 int error = 0;
 say("mi8cam: stage=%u begin\n", stage);
 if (stage == 7) error = mi8_raw_dev_make();
 if (stage && mi8_cam_start_delay_ms) {
  say("mi8cam: deferred_ms=%u no camera hardware touched\n", mi8_cam_start_delay_ms);
  mi8_cam_observe_wait(mi8_cam_start_delay_ms);
 }
 if (stage >= 1 && stage <= 3) {
  const unsigned pins[] = {75, 99, 119};
  const vm_offset_t pin_addresses[] = {
   MI8_CAM_TLMM_EAST + 75 * MI8_CAM_PIN_STRIDE,
   MI8_CAM_TLMM_NORTH + 99 * MI8_CAM_PIN_STRIDE,
   MI8_CAM_TLMM_NORTH + 119 * MI8_CAM_PIN_STRIDE,
  };
  for (unsigned i = 0; i < 3; i++) {
   struct mi8_cam_pin pin = {0};
   say("mi8cam: snapshot GPIO%u pending\n", pins[i]);
   mi8_cam_checkpoint("pin-snapshot");
   if (!mi8_cam_pin_open(&pin, pin_addresses[i])) { error = EIO; break; }
   say("mi8cam: GPIO%u cfg=%#x io=%#x\n", pins[i], rd(pin.reg), rd(pin.reg + 4));
   mi8_cam_pin_close(&pin, false);
  }
 }
 /* Reference hardware evidence: the module EEPROM (0x50/0x51) only answers
  * after the main sensor's complete rail/reset/MCLK sequence, not after the
  * EEPROM module's isolated VIO-only step. Stage 2 keeps that negative test;
  * stage 3 jumps straight to the full power/ID transaction and also reads the
  * EEPROM marker while the bus is powered. */
 if (stage == 2 && !error) error = mi8_cam_eeprom();
 if (stage == 3 && !error) error = mi8_imx363_read_id();
#ifndef MI8_CAMERA_HOST_TEST
 if (stage == 4) error = mi8_tpg_capture();
 if (stage == 5) error = mi8_raw_capture();
 if (stage == 6) error = mi8_raw_continuous_capture();
#endif
 say("mi8cam: stage=%u end result=%d\n", stage, error);
 thread_terminate(current_thread());
}
