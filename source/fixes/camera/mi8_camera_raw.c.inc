/*
 * Mi 8 camera stage 5: the real rear IMX363, mode 2, 1920x1080 RAW10
 * through CSIPHY0 -> CSID0 RDI0 -> IFE0 write master 0 -> private apps-SMMU
 * window.  This is one bounded RAM diagnostic frame, not the streaming
 * provider.  PM/clock constants and the sequence follow Bergamota's working
 * dipper_camera.c (s0_up / c4_up); the apps-SMMU bank and page-table setup
 * are the already RAM-tested helpers from mi8_camera_tpg.c.inc.
 */
#ifndef MI8_CAMERA_RAW_INCLUDED
#define MI8_CAMERA_RAW_INCLUDED
#include <sys/conf.h>
#include <sys/uio.h>
#include <kern/locks.h>

#ifndef MI8_RAW_NATIVE
#define MI8_RAW_NATIVE                0
#endif
#if MI8_RAW_NATIVE
#define MI8_MAIN_W                    4032u
#define MI8_MAIN_H                    3024u
#define MI8_MAIN_STRIDE               5040u
#define MI8_MAIN_FLL                  3140u
#define MI8_MAIN_LINE_NS              21231u
#define MI8_MAIN_SETTLE               16u
#else
#define MI8_MAIN_W                    1920u
#define MI8_MAIN_H                    1080u
#define MI8_MAIN_STRIDE               2400u
#define MI8_MAIN_FLL                  2460u
#define MI8_MAIN_LINE_NS              13530u
#define MI8_MAIN_SETTLE               17u
#endif
#define MI8_RAW_W                     (mi8_raw_profile->width)
#define MI8_RAW_H                     (mi8_raw_profile->height)
#define MI8_RAW_STRIDE                (mi8_raw_profile->stride)
#define MI8_RAW_FLL                   (mi8_raw_profile->frame_lines)
#define MI8_RAW_LINE_NS               (mi8_raw_profile->line_ns)
#define MI8_RAW_SETTLE                (mi8_raw_profile->settle)
#define MI8_RAW_FLL_MAX               (2u * MI8_RAW_FLL)
#define MI8_RAW_STOP_MS               ((MI8_RAW_FLL_MAX * (uint64_t)MI8_RAW_LINE_NS + 999999u) / 1000000u + 10u)
#define MI8_RAW_FRAME                 (MI8_RAW_STRIDE * MI8_RAW_H)
#define MI8_RAW_GUARD                 0x40000u
#define MI8_RAW_BUF                   (MI8_RAW_FRAME + MI8_RAW_GUARD)
#define MI8_RAW_FILL                  0xa5u
#define MI8_RAW_IOVA                  MI8_TPG_SMMU_32BIT_IOVA
#define MI8_RAW_STREAM_BUFS           3u
#define MI8_RAW_STREAM_FRAMES         60u

#define MI8_RAW_CSIPHY_PA             (0x0ac65000ul + 0x1000ul * mi8_raw_profile->phy)
#define MI8_RAW_CSIPHY_SIZE           0x1000ul
#define MI8_RAW_REFGEN_PA             0x00ff1000ul
#define MI8_RAW_REFGEN_SIZE           0x1000ul
#define MI8_RAW_CSIPHY_CBCR           0x5020u
#define MI8_RAW_PHYTIMER_CMD          0x5004u
#define MI8_RAW_PHYTIMER_CBCR         0x501cu
#define MI8_RAW_MCLK0_CMD             (0x4004u + 0x20u * mi8_raw_profile->mclk)
#define MI8_RAW_MCLK0_CFG             (MI8_RAW_MCLK0_CMD + 4u)
#define MI8_RAW_MCLK0_M               (MI8_RAW_MCLK0_CMD + 8u)
#define MI8_RAW_MCLK0_N               (MI8_RAW_MCLK0_CMD + 12u)
#define MI8_RAW_MCLK0_D               (MI8_RAW_MCLK0_CMD + 16u)
#define MI8_RAW_MCLK0_CBCR            (MI8_RAW_MCLK0_CMD + 24u)
#define MI8_RAW_PLL2                  0x2000u
#define MI8_RAW_PLL3                  0x3000u
#define MI8_RAW_PLL_MODE              0x00u
#define MI8_RAW_PLL_L                 0x04u
#define MI8_RAW_PLL_USER              0x0cu
#define MI8_RAW_PLL_OPMODE            0x2cu
#define MI8_RAW_PLL_FRAC              0x38u
#define MI8_RAW_PLL_OUTCTRL            0x1u
#define MI8_RAW_PLL_RESET_N            0x4u
#define MI8_RAW_PLL_BYPASS_UPD         (1u << 23)
#define MI8_RAW_PLL_LOCK_DET           (1u << 31)
#define MI8_RAW_CSID_RDI_EN            0x308u
#define MI8_RAW_CSID_RX_CFG0           0x100u
#define MI8_RAW_CSID_RX_CFG1           0x104u
#define MI8_RAW_CSID_CAP_HEADER        0x108u

struct mi8_raw_seq {
	uint16_t reg;
	uint8_t op;
	uint8_t pad;
	uint32_t val;
};

static const struct mi8_raw_seq mi8_raw_seq[] = {
#ifndef MI8_CAMERA_HOST_TEST
/*__MI8_RAW_SEQ__*/
#else
	{ 0x0112, 0, 0, 0x0a }, { 0x0340, 0, 0, 0x04 }, { 0x0341, 0, 0, 0xce },
#endif
};

static const struct mi8_raw_seq mi8_tele_seq[] = {
/*__MI8_TELE_SEQ__*/
};
static const struct mi8_raw_seq mi8_front_seq[] = {
/*__MI8_FRONT_SEQ__*/
};

enum { MI8_RAW_SDA, MI8_RAW_SCL, MI8_RAW_RESET, MI8_RAW_MCLK, MI8_RAW_VANA,
       MI8_RAW_CUSTOM, MI8_RAW_VIO, MI8_RAW_VDIG, MI8_RAW_VIO_AUX, MI8_RAW_VDIG_AUX, MI8_RAW_PIN_COUNT };
#define MI8_PIN(tile, gpio) (MI8_CAM_TLMM_##tile + (gpio) * MI8_CAM_PIN_STRIDE)
struct mi8_raw_profile {
	const char *name;
	uint32_t sensor, address, id_reg, id;
	uint32_t width, height, stride, frame_lines, line_ns, settle, phy, mclk, bayer;
	bool smia_gain;
	uint32_t pm_gpio;
	vm_offset_t vaf;
	vm_offset_t pins[MI8_RAW_PIN_COUNT];
	const struct mi8_raw_seq *sequence;
	unsigned sequence_count;
};
static const struct mi8_raw_profile mi8_raw_profiles[] = {
	{ "IMX363 rear wide", 1, 0x1a, 0x0016, 0x0363,
	  MI8_MAIN_W, MI8_MAIN_H, MI8_MAIN_STRIDE, MI8_MAIN_FLL, MI8_MAIN_LINE_NS, MI8_MAIN_SETTLE, 0, 0, 0, false, 11,
	  MI8_PIN(SOUTH, 26), { MI8_PIN(SOUTH, 17), MI8_PIN(SOUTH, 18), MI8_PIN(NORTH, 119), MI8_PIN(SOUTH, 13),
	    MI8_PIN(SOUTH, 12), MI8_PIN(SOUTH, 40), MI8_PIN(EAST, 75), MI8_PIN(NORTH, 99) },
	  mi8_raw_seq, sizeof(mi8_raw_seq) / sizeof(mi8_raw_seq[0]) },
	{ "S5K3T1 front", 2, 0x2d, 0x0000, 0x3141,
	  2592, 1940, 3248, 2040, 16340, 16, 2, 2, 1, true, 9, 0,
	  { MI8_PIN(SOUTH, 17), MI8_PIN(SOUTH, 18), MI8_PIN(NORTH, 104), MI8_PIN(SOUTH, 15),
	    MI8_PIN(NORTH, 80), 0, 0, 0, MI8_PIN(EAST, 75), MI8_PIN(NORTH, 99) },
	  mi8_front_seq, sizeof(mi8_front_seq) / sizeof(mi8_front_seq[0]) },
	{ "S5K3M3 rear tele", 3, 0x10, 0x0002, 0xb001,
	  2104, 1560, 2640, 2282, 14607, 16, 1, 3, 1, true, 0,
	  MI8_PIN(SOUTH, 21), { MI8_PIN(SOUTH, 19), MI8_PIN(SOUTH, 20), MI8_PIN(EAST, 43), MI8_PIN(SOUTH, 16),
	    MI8_PIN(NORTH, 121), 0, MI8_PIN(SOUTH, 36), MI8_PIN(EAST, 39), MI8_PIN(EAST, 75), MI8_PIN(NORTH, 99) },
	  mi8_tele_seq, sizeof(mi8_tele_seq) / sizeof(mi8_tele_seq[0]) },
};
static const struct mi8_raw_profile *mi8_raw_profile = &mi8_raw_profiles[0];

static bool
mi8_raw_select_sensor(uint32_t sensor)
{
	if (sensor < 1 || sensor > 3 || mi8_raw_profiles[sensor - 1].sequence_count < 4) return false;
	mi8_raw_profile = &mi8_raw_profiles[sensor - 1];
	return true;
}

static const struct {
	const char *name;
	uint32_t cmd, cfg;
} mi8_raw_rcgs[] = {
	{ "slow_ahb", 0x6054u, 0x000u },
	{ "cphy_rx", 0x9060u, 0x501u },
	{ "ife_0", 0x900cu, 0x102u },
	{ "ife_0_csid", 0x9038u, 0x501u },
	{ "csi0phytimer", MI8_RAW_PHYTIMER_CMD, 0x103u },
};
#define MI8_RAW_NRCG (sizeof(mi8_raw_rcgs) / sizeof(mi8_raw_rcgs[0]))

static const struct {
	const char *name;
	uint32_t cbcr;
} mi8_raw_branches[] = {
	{ "cpas_ahb", 0xb11cu }, { "soc_ahb", 0xb13cu }, { "camnoc_axi", 0xb124u },
	{ "ife_0_axi", 0x907cu }, { "ife_0", 0x9024u }, { "ife_0_csid", 0x9050u },
	{ "ife_0_cphy_rx", 0x9078u }, { "csiphy0", MI8_RAW_CSIPHY_CBCR },
	{ "csi0phytimer", MI8_RAW_PHYTIMER_CBCR },
};
#define MI8_RAW_NBR (sizeof(mi8_raw_branches) / sizeof(mi8_raw_branches[0]))

/* Linux camss-csiphy-3ph-1-0.c lane table for SDM845, 4 data lanes + clock. */
static const struct { uint16_t off; uint8_t val; uint8_t settle; } mi8_raw_lanes[] = {
	{ 0x0004, 0x0c, 0 }, { 0x002c, 0x01, 0 }, { 0x0034, 0x0f, 0 }, { 0x001c, 0x0a, 0 },
	{ 0x0014, 0x60, 0 }, { 0x003c, 0xb8, 0 }, { 0x0000, 0x91, 0 }, { 0x0008, 0x00, 1 },
	{ 0x0010, 0x52, 0 }, { 0x0038, 0xfe, 0 }, { 0x0060, 0x00, 0 }, { 0x0064, 0x7f, 0 },
	{ 0x0704, 0x0c, 0 }, { 0x072c, 0x01, 0 }, { 0x0734, 0x0f, 0 }, { 0x071c, 0x0a, 0 },
	{ 0x0714, 0x60, 0 }, { 0x0728, 0x04, 0 }, { 0x073c, 0xb8, 0 }, { 0x0700, 0x80, 0 },
	{ 0x0708, 0x14, 1 }, { 0x070c, 0xa5, 0 }, { 0x0710, 0x52, 0 }, { 0x0738, 0x1f, 0 },
	{ 0x0760, 0x00, 0 }, { 0x0764, 0x7f, 0 },
	{ 0x0204, 0x0c, 0 }, { 0x022c, 0x01, 0 }, { 0x0234, 0x0f, 0 }, { 0x021c, 0x0a, 0 },
	{ 0x0214, 0x60, 0 }, { 0x023c, 0xb8, 0 }, { 0x0200, 0x91, 0 }, { 0x0208, 0x00, 1 },
	{ 0x0210, 0x52, 0 }, { 0x0238, 0xfe, 0 }, { 0x0260, 0x00, 0 }, { 0x0264, 0x7f, 0 },
	{ 0x0404, 0x0c, 0 }, { 0x042c, 0x01, 0 }, { 0x0434, 0x0f, 0 }, { 0x041c, 0x0a, 0 },
	{ 0x0414, 0x60, 0 }, { 0x043c, 0xb8, 0 }, { 0x0400, 0x91, 0 }, { 0x0408, 0x00, 1 },
	{ 0x0410, 0x52, 0 }, { 0x0438, 0xfe, 0 }, { 0x0460, 0x00, 0 }, { 0x0464, 0x7f, 0 },
	{ 0x0604, 0x0c, 0 }, { 0x062c, 0x01, 0 }, { 0x0634, 0x0f, 0 }, { 0x061c, 0x0a, 0 },
	{ 0x0614, 0x60, 0 }, { 0x063c, 0xb8, 0 }, { 0x0600, 0x91, 0 }, { 0x0608, 0x00, 1 },
	{ 0x0610, 0x52, 0 }, { 0x0638, 0xfe, 0 }, { 0x0660, 0x00, 0 }, { 0x0664, 0x7f, 0 },
};
#define MI8_RAW_NLANES (sizeof(mi8_raw_lanes) / sizeof(mi8_raw_lanes[0]))

struct mi8_raw_state {
	struct mi8_tpg_hw hw;
	struct mi8_tpg_smmu smmu;
	struct mi8_cam_pin pins[MI8_RAW_PIN_COUNT];
	bool changed[MI8_RAW_PIN_COUNT];
	struct mi8_cam_pmic pmic;
	struct mi8_cam_rail bob, l22;
	vm_offset_t buffer, csiphy_map, refgen_map;
	vm_size_t buffer_size, csiphy_map_size, refgen_map_size;
	vm_offset_t csiphy, refgen;
	bool maps_open, phy_on, refgen_set, clocks_up, mclk_on;
	bool xo_owned, axi_owned, top_owned, ife_owned, pll2_owned, pll3_owned;
	uint32_t old_xo, old_axi, old_top, old_ife, pll2_was, pll3_was;
	unsigned nrcg, nbr;
	uint32_t rcg_cmd[MI8_RAW_NRCG], rcg_cfg[MI8_RAW_NRCG];
	uint32_t br_old[MI8_RAW_NBR];
	uint32_t mclk_old_cmd, mclk_old_cfg, mclk_old_m, mclk_old_n, mclk_old_d, mclk_old_cbcr;
	uint32_t rg_bias, rg_bg;
	bool blocks_touched, sensor_open, stream_on, pmic_open, sensor_powered;
	struct mi8_cam_pin vaf;
	bool vaf_changed, af_ready;
	uint32_t lens;
};

static struct {
	bool frame_done;
	uint32_t changed, guard_changed, fnv;
	unsigned rows_mean[5];
	bool slot_done[MI8_RAW_STREAM_BUFS];
	uint32_t slot_changed[MI8_RAW_STREAM_BUFS];
	uint32_t slot_guard[MI8_RAW_STREAM_BUFS];
	uint32_t slot_fnv[MI8_RAW_STREAM_BUFS];
	unsigned slot_rows[MI8_RAW_STREAM_BUFS][5];
	unsigned stream_frames;
	unsigned long long min_gap_us, max_gap_us, total_us;
} mi8_raw_last;

/* stage 7: the same session publishes only completed slots to the cdev. */
static volatile int mi8_raw_dev_mode, mi8_raw_dev_stop, mi8_raw_dev_running;
static volatile bool mi8_raw_dev_active;
static volatile vm_offset_t mi8_raw_dev_base;
static volatile vm_size_t mi8_raw_dev_slot_bytes;
static volatile unsigned mi8_raw_dev_slot;
static unsigned mi8_raw_dev_read_slot = MI8_RAW_STREAM_BUFS;
static volatile uint64_t mi8_raw_dev_seq;
static uint64_t mi8_raw_dev_frame_time;
static uint32_t mi8_raw_dev_frame_exposure, mi8_raw_dev_frame_gain, mi8_raw_dev_frame_length;
static uint64_t mi8_raw_dev_given;
static unsigned mi8_raw_dev_threads;
static LCK_GRP_DECLARE(mi8_raw_device_group, "mi8-camera");
static LCK_MTX_DECLARE(mi8_raw_frame_lock, &mi8_raw_device_group);
static LCK_MTX_DECLARE(mi8_raw_keep_lock, &mi8_raw_device_group);
static vm_offset_t mi8_raw_keep;
extern uint64_t loader_recording[3];
static volatile uint32_t mi8_raw_dev_header_sensor = 1;
static uint32_t mi8_raw_requested_sensor = 1;
static bool mi8_raw_sensor_selected;
/* Commands are consumed only by the capture thread, which owns the I2C bus. */
static uint64_t mi8_raw_pending_exposure;
static uint32_t mi8_raw_pending_focus = UINT32_MAX;
static volatile uint32_t mi8_raw_dev_focus = UINT32_MAX;
static volatile uint32_t mi8_raw_dev_lines = 1214, mi8_raw_dev_gain = 32, mi8_raw_dev_frame_lines = MI8_MAIN_FLL;
static volatile int mi8_raw_dev_ae_enabled = 1;

static bool mi8_raw_i2c_write(const struct mi8_cam_pin *, const struct mi8_cam_pin *, uint8_t, uint16_t, const uint8_t *, unsigned);

static bool
mi8_raw_dev_program_exposure(struct mi8_raw_state *s, uint32_t lines, uint32_t gain, uint32_t fll)
{
	uint8_t hold = 1, release = 0;
	uint32_t code;
	if (lines < 4) lines = 4;
	if (fll < MI8_RAW_FLL) fll = MI8_RAW_FLL;
	if (fll > MI8_RAW_FLL_MAX) fll = MI8_RAW_FLL_MAX;
	if (lines > fll - 8) lines = fll - 8;
	if (gain < 32) gain = 32;
	if (gain > (mi8_raw_profile->smia_gain ? 512u : 480u)) gain = mi8_raw_profile->smia_gain ? 512u : 480u;
	code = mi8_raw_profile->smia_gain ? gain : 512u - (16384u + gain / 2) / gain;
	if (!mi8_raw_profile->smia_gain && code > 480) code = 480;
	uint8_t f[2] = { (uint8_t)(fll >> 8), (uint8_t)fll };
	uint8_t e[4] = { (uint8_t)(lines >> 8), (uint8_t)lines, (uint8_t)(code >> 8), (uint8_t)code };
	uint8_t d[8] = { 1, 0, 1, 0, 1, 0, 1, 0 };
	if (!s || !s->stream_on || !s->pins[MI8_RAW_SDA].page || !s->pins[MI8_RAW_SCL].page) return false;
	const struct mi8_cam_pin *sda = &s->pins[MI8_RAW_SDA], *scl = &s->pins[MI8_RAW_SCL];
	uint8_t address = (uint8_t)mi8_raw_profile->address;
	bool ok = mi8_raw_i2c_write(sda, scl, address, 0x0104, &hold, 1) &&
	    mi8_raw_i2c_write(sda, scl, address, 0x0340, f, 2) &&
	    mi8_raw_i2c_write(sda, scl, address, 0x0202, e, 4) &&
	    mi8_raw_i2c_write(sda, scl, address, 0x020e, d, 8);
	(void)mi8_raw_i2c_write(sda, scl, address, 0x0104, &release, 1);
	if (ok) {
		mi8_raw_dev_lines = lines; mi8_raw_dev_gain = gain; mi8_raw_dev_frame_lines = fll;
		say("mi8cam: camdev AE lines=%u gain_unit=%u acode=%u fll=%u applied%s\n", lines, gain, code, fll,
		    mi8_raw_dev_ae_enabled ? "" : " (static, dynamic commands off)");
	}
	return ok;
}

struct mi8_raw_rwframe {
	char magic[8];
	uint32_t header_bytes, width, height, stride, format, bayer, black;
	uint64_t sequence, time;
	uint32_t exposure_lines, line_ns, gain, gain_unity, gain_max;
	uint32_t frame_lines, frame_lines_min, frame_lines_max, margin;
	uint32_t sensor, focus, reserved[5];
};

static bool
mi8_raw_i2c_write(const struct mi8_cam_pin *sda, const struct mi8_cam_pin *scl,
    uint8_t address, uint16_t reg, const uint8_t *bytes, unsigned length)
{
	bool ok = false;
	if (!mi8_cam_start(sda, scl)) goto stop;
	if (!mi8_cam_send(sda, scl, address << 1) ||
	    !mi8_cam_send(sda, scl, (uint8_t)(reg >> 8)) ||
	    !mi8_cam_send(sda, scl, (uint8_t)reg)) goto stop;
	ok = true;
	for (unsigned i = 0; i < length; i++) {
		if (!mi8_cam_send(sda, scl, bytes[i])) {
			ok = false;
			break;
		}
	}
stop:
	mi8_cam_line(scl, false);
	mi8_cam_line(sda, false);
	bool stopped = mi8_cam_scl_high(scl);
	mi8_cam_line(sda, true);
	return ok && stopped;
}

static bool
mi8_raw_write8(struct mi8_raw_state *s, uint16_t reg, uint8_t value)
{
	return mi8_raw_i2c_write(&s->pins[MI8_RAW_SDA], &s->pins[MI8_RAW_SCL], (uint8_t)mi8_raw_profile->address, reg, &value, 1);
}

/* The Semco IMX363 module uses AK7372, 8-bit address 0x18 (7-bit 0x0c).
 * Its register address is one byte, unlike the sensor's two-byte address. */
static bool
mi8_raw_af_write(struct mi8_raw_state *s, uint8_t reg, const uint8_t *data, unsigned count)
{
	const struct mi8_cam_pin *sda = &s->pins[MI8_RAW_SDA], *scl = &s->pins[MI8_RAW_SCL];
	bool ok = mi8_cam_start(sda, scl) && mi8_cam_send(sda, scl, 0x18) && mi8_cam_send(sda, scl, reg);
	for (unsigned i = 0; ok && i < count; i++) ok = mi8_cam_send(sda, scl, data[i]);
	mi8_cam_line(scl, false);
	mi8_cam_line(sda, false);
	bool stopped = mi8_cam_scl_high(scl);
	mi8_cam_line(sda, true);
	return ok && stopped;
}

static bool
mi8_raw_af_move(struct mi8_raw_state *s, uint32_t target)
{
	if (!s->af_ready || target > 1023) return false;
	while (s->lens != target) {
		uint32_t next = target > s->lens ? s->lens + MIN(48u, target - s->lens) :
		    s->lens - MIN(48u, s->lens - target);
		uint16_t code = (uint16_t)(next << 6);
		uint8_t data[] = { (uint8_t)(code >> 8), (uint8_t)code };
		if (!mi8_raw_af_write(s, 0, data, sizeof(data))) return false;
		s->lens = next;
		delay(3000);
	}
	return true;
}

static void
mi8_raw_af_up(struct mi8_raw_state *s)
{
	/* Dipper's actuator_rear_regulator is GPIO26 on TLMM SOUTH. */
	if (!mi8_raw_profile->vaf || !mi8_cam_pin_open(&s->vaf, mi8_raw_profile->vaf) ||
	    (s->vaf.config & 0x3cu)) return;
	s->vaf_changed = true;
	if (!mi8_cam_output(&s->vaf, true)) return;
	delay(10000);
	const uint8_t init[] = { 0x3c, 0, 0 };
	for (unsigned i = 0; i < sizeof(init); i++) {
		if (!mi8_raw_af_write(s, (uint8_t)i, &init[i], 1)) {
			say("mi8cam: AK7372 init NACK reg=%u\n", i);
			return;
		}
		delay(100);
	}
	s->lens = 240;
	s->af_ready = true;
	say("mi8cam: AK7372 ready lens=%u\n", s->lens);
}

static void
mi8_raw_af_down(struct mi8_raw_state *s)
{
	if (s->af_ready) (void)mi8_raw_af_move(s, 0);
	s->af_ready = false;
	if (s->vaf_changed) (void)mi8_cam_output(&s->vaf, false);
	(void)mi8_cam_pin_close(&s->vaf, s->vaf_changed);
	memset(&s->vaf, 0, sizeof(s->vaf));
	s->vaf_changed = false;
}

static int
mi8_raw_read8(struct mi8_raw_state *s, uint16_t reg)
{
	uint8_t v = 0;
	if (!mi8_cam_read(&s->pins[MI8_RAW_SDA], &s->pins[MI8_RAW_SCL], (uint8_t)mi8_raw_profile->address, reg, &v, 1)) {
		return -1;
	}
	return v;
}

static bool
mi8_raw_settle_count(struct mi8_raw_state *s, unsigned settle)
{
	for (unsigned i = 0; i < MI8_RAW_NLANES; i++) {
		if (mi8_raw_lanes[i].settle) {
			mi8_tpg_mmio_wr(s->csiphy, mi8_raw_lanes[i].off, settle);
		}
	}
	return true;
}

static bool
mi8_raw_pll_on(struct mi8_raw_state *s, uint32_t base, uint32_t l, uint32_t even)
{
	uint32_t mode = rd(s->hw.camcc + base + MI8_RAW_PLL_MODE);
	uint32_t op = rd(s->hw.camcc + base + MI8_RAW_PLL_OPMODE);
	uint32_t *was = base == MI8_RAW_PLL2 ? &s->pll2_was : &s->pll3_was;
	bool *owned = base == MI8_RAW_PLL2 ? &s->pll2_owned : &s->pll3_owned;
	*was = mode;
	if ((mode & MI8_RAW_PLL_OUTCTRL) && (op & 1u)) {
		say("mi8cam: raw PLL %#x already running (mode=%#x L=%#x)\n",
		    base, mode, rd(s->hw.camcc + base + MI8_RAW_PLL_L));
		*owned = false;
		return (mode & MI8_RAW_PLL_LOCK_DET) != 0;
	}
	*owned = true;
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_L, l);
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_FRAC, 0);
	uint32_t user = rd(s->hw.camcc + base + MI8_RAW_PLL_USER);
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_USER, (user & ~0xf07u) | (even << 8));
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_MODE, mode | MI8_RAW_PLL_BYPASS_UPD);
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_MODE, mode | MI8_RAW_PLL_BYPASS_UPD | MI8_RAW_PLL_RESET_N);
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_MODE,
	    (mode | MI8_RAW_PLL_BYPASS_UPD | MI8_RAW_PLL_RESET_N) & ~MI8_RAW_PLL_OUTCTRL);
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_OPMODE, 0);
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_MODE, mode | MI8_RAW_PLL_BYPASS_UPD | MI8_RAW_PLL_RESET_N);
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_OPMODE, 1);
	bool locked = mi8_tpg_wait_set(s->hw.camcc, base + MI8_RAW_PLL_MODE, MI8_RAW_PLL_LOCK_DET, 2000);
	if (locked) {
		mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_USER,
		    rd(s->hw.camcc + base + MI8_RAW_PLL_USER) | 0x7u);
		mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_MODE,
		    rd(s->hw.camcc + base + MI8_RAW_PLL_MODE) | MI8_RAW_PLL_OUTCTRL);
	}
	say("mi8cam: raw PLL %#x L=%#x even=%u %s mode=%#x user=%#x opmode=%#x\n",
	    base, l, even, locked ? "LOCKED" : "NOT LOCKED",
	    rd(s->hw.camcc + base + MI8_RAW_PLL_MODE),
	    rd(s->hw.camcc + base + MI8_RAW_PLL_USER),
	    rd(s->hw.camcc + base + MI8_RAW_PLL_OPMODE));
	return locked;
}

static void
mi8_raw_pll_off(struct mi8_raw_state *s, uint32_t base, uint32_t was)
{
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_MODE,
	    rd(s->hw.camcc + base + MI8_RAW_PLL_MODE) & ~MI8_RAW_PLL_OUTCTRL);
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_USER,
	    rd(s->hw.camcc + base + MI8_RAW_PLL_USER) & ~0x7u);
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_OPMODE, 0);
	mi8_tpg_mmio_wr(s->hw.camcc, base + MI8_RAW_PLL_MODE, was);
}

static int
mi8_raw_clocks_up(struct mi8_raw_state *s)
{
	uint32_t v;
	s->old_xo = rd(s->hw.gcc + MI8_TPG_GCC_XO);
	s->old_axi = rd(s->hw.gcc + MI8_TPG_GCC_AXI);
	s->old_top = rd(s->hw.camcc + MI8_TPG_TITAN_GDSCR);
	s->old_ife = rd(s->hw.camcc + MI8_TPG_IFE0_GDSCR);
	say("mi8cam: raw clock entry XO=%#x AXI=%#x top=%#x ife=%#x\n",
	    s->old_xo, s->old_axi, s->old_top, s->old_ife);
	if (s->old_xo & MI8_TPG_CBCR_OFF) {
		s->xo_owned = true;
		mi8_tpg_mmio_wr(s->hw.gcc, MI8_TPG_GCC_XO, s->old_xo | MI8_TPG_CBCR_ENABLE);
		if (!mi8_tpg_wait_clear(s->hw.gcc, MI8_TPG_GCC_XO, MI8_TPG_CBCR_OFF, 500)) return EIO;
	}
	if (!(s->old_axi & MI8_TPG_CBCR_ENABLE)) {
		s->axi_owned = true;
		mi8_tpg_mmio_wr(s->hw.gcc, MI8_TPG_GCC_AXI, s->old_axi | MI8_TPG_CBCR_ENABLE);
		(void)mi8_tpg_wait_clear(s->hw.gcc, MI8_TPG_GCC_AXI, MI8_TPG_CBCR_OFF, 500);
	}
	if (!(s->old_top & MI8_TPG_GDSC_PWR_ON)) {
		s->top_owned = true;
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_TPG_TITAN_GDSCR, s->old_top & ~MI8_TPG_GDSC_COLLAPSE);
		if (!mi8_tpg_wait_set(s->hw.camcc, MI8_TPG_TITAN_GDSCR, MI8_TPG_GDSC_PWR_ON, 10000)) return EIO;
	}
	if (!(s->old_ife & MI8_TPG_GDSC_PWR_ON)) {
		s->ife_owned = true;
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_TPG_IFE0_GDSCR, s->old_ife & ~MI8_TPG_GDSC_COLLAPSE);
		if (!mi8_tpg_wait_set(s->hw.camcc, MI8_TPG_IFE0_GDSCR, MI8_TPG_GDSC_PWR_ON, 10000)) return EIO;
	}
	if (!mi8_raw_pll_on(s, MI8_RAW_PLL2, 0x32, 1) ||
	    !mi8_raw_pll_on(s, MI8_RAW_PLL3, 0x14, 0)) {
		return EIO;
	}
	for (unsigned i = 0; i < MI8_RAW_NRCG; i++) {
		uint32_t cmd = mi8_raw_rcgs[i].cmd + (i == MI8_RAW_NRCG - 1 ? 0x24u * mi8_raw_profile->phy : 0u);
		s->rcg_cmd[i] = rd(s->hw.camcc + cmd);
		s->rcg_cfg[i] = rd(s->hw.camcc + cmd + 4);
		s->nrcg = i + 1;
		mi8_tpg_mmio_wr(s->hw.camcc, cmd + 4, mi8_raw_rcgs[i].cfg);
		mi8_tpg_mmio_wr(s->hw.camcc, cmd, rd(s->hw.camcc + cmd) | MI8_TPG_RCG_UPDATE);
		bool upd = mi8_tpg_wait_clear(s->hw.camcc, cmd, MI8_TPG_RCG_UPDATE, 1000);
		mi8_tpg_mmio_wr(s->hw.camcc, cmd, rd(s->hw.camcc + cmd) | MI8_TPG_RCG_ROOT_EN);
		bool on = mi8_tpg_wait_clear(s->hw.camcc, cmd, MI8_TPG_RCG_ROOT_OFF, 1000);
		say("mi8cam: raw rcg %s was cmd=%#x cfg=%#x now cmd=%#x cfg=%#x%s%s\n",
		    mi8_raw_rcgs[i].name, s->rcg_cmd[i], s->rcg_cfg[i],
		    rd(s->hw.camcc + cmd), rd(s->hw.camcc + cmd + 4),
		    upd ? "" : " UPDATE_STUCK", on ? "" : " ROOT_OFF");
		if (!upd || !on) return EIO;
	}
	for (unsigned i = 0; i < MI8_RAW_NBR; i++) {
		uint32_t off = mi8_raw_branches[i].cbcr + (i >= MI8_RAW_NBR - 2 ? 0x24u * mi8_raw_profile->phy : 0u);
		s->br_old[i] = rd(s->hw.camcc + off);
		s->nbr = i + 1;
		mi8_tpg_mmio_wr(s->hw.camcc, off, s->br_old[i] | MI8_TPG_CBCR_ENABLE);
		if (!mi8_tpg_wait_clear(s->hw.camcc, off, MI8_TPG_CBCR_OFF, 1000)) {
			say("mi8cam: raw branch %s did not start (%#x)\n",
			    mi8_raw_branches[i].name, rd(s->hw.camcc + off));
			return EIO;
		}
	}
	say("mi8cam: raw clocks %u RCGs and %u branches running\n", s->nrcg, s->nbr);
	return 0;
}

static void
mi8_raw_clocks_down(struct mi8_raw_state *s)
{
	for (unsigned i = s->nbr; i-- > 0;) {
		uint32_t off = mi8_raw_branches[i].cbcr + (i >= MI8_RAW_NBR - 2 ? 0x24u * mi8_raw_profile->phy : 0u);
		mi8_tpg_mmio_wr(s->hw.camcc, off, s->br_old[i]);
		if (!(s->br_old[i] & MI8_TPG_CBCR_ENABLE)) {
			(void)mi8_tpg_wait_set(s->hw.camcc, off, MI8_TPG_CBCR_OFF, 500);
		}
	}
	for (unsigned i = s->nrcg; i-- > 0;) {
		uint32_t cmd = mi8_raw_rcgs[i].cmd + (i == MI8_RAW_NRCG - 1 ? 0x24u * mi8_raw_profile->phy : 0u);
		if (!(s->rcg_cmd[i] & MI8_TPG_RCG_ROOT_EN)) {
			mi8_tpg_mmio_wr(s->hw.camcc, cmd, rd(s->hw.camcc + cmd) & ~MI8_TPG_RCG_ROOT_EN);
			(void)mi8_tpg_wait_set(s->hw.camcc, cmd, MI8_TPG_RCG_ROOT_OFF, 1000);
		}
		mi8_tpg_mmio_wr(s->hw.camcc, cmd + 4, s->rcg_cfg[i]);
		mi8_tpg_mmio_wr(s->hw.camcc, cmd, rd(s->hw.camcc + cmd) | MI8_TPG_RCG_UPDATE);
		(void)mi8_tpg_wait_clear(s->hw.camcc, cmd, MI8_TPG_RCG_UPDATE, 1000);
		mi8_tpg_mmio_wr(s->hw.camcc, cmd, s->rcg_cmd[i]);
	}
	if (s->pll3_owned) mi8_raw_pll_off(s, MI8_RAW_PLL3, s->pll3_was);
	if (s->pll2_owned) mi8_raw_pll_off(s, MI8_RAW_PLL2, s->pll2_was);
	if (s->ife_owned) {
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_TPG_IFE0_GDSCR, s->old_ife);
		(void)mi8_tpg_wait_clear(s->hw.camcc, MI8_TPG_IFE0_GDSCR, MI8_TPG_GDSC_PWR_ON, 10000);
	}
	if (s->top_owned) {
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_TPG_TITAN_GDSCR, s->old_top);
		(void)mi8_tpg_wait_clear(s->hw.camcc, MI8_TPG_TITAN_GDSCR, MI8_TPG_GDSC_PWR_ON, 10000);
	}
	if (s->axi_owned) {
		mi8_tpg_mmio_wr(s->hw.gcc, MI8_TPG_GCC_AXI, s->old_axi);
		(void)mi8_tpg_wait_set(s->hw.gcc, MI8_TPG_GCC_AXI, MI8_TPG_CBCR_OFF, 500);
	}
	if (s->xo_owned) {
		mi8_tpg_mmio_wr(s->hw.gcc, MI8_TPG_GCC_XO, s->old_xo);
		(void)mi8_tpg_wait_set(s->hw.gcc, MI8_TPG_GCC_XO, MI8_TPG_CBCR_OFF, 500);
	}
	say("mi8cam: raw clocks down XO=%#x AXI=%#x top=%#x ife=%#x\n",
	    rd(s->hw.gcc + MI8_TPG_GCC_XO), rd(s->hw.gcc + MI8_TPG_GCC_AXI),
	    rd(s->hw.camcc + MI8_TPG_TITAN_GDSCR), rd(s->hw.camcc + MI8_TPG_IFE0_GDSCR));
}

static bool
mi8_raw_map_extra(struct mi8_raw_state *s)
{
	vm_offset_t base;
	base = MI8_TPG_MAP_DOWN(MI8_RAW_CSIPHY_PA);
	s->csiphy_map_size = MI8_TPG_MAP_SPAN(MI8_RAW_CSIPHY_PA, MI8_RAW_CSIPHY_SIZE);
	s->csiphy_map = ml_io_map_unmappable(base, s->csiphy_map_size, VM_WIMG_IO);
	if (!s->csiphy_map) return false;
	s->csiphy = s->csiphy_map + (MI8_RAW_CSIPHY_PA - base);
	base = MI8_TPG_MAP_DOWN(MI8_RAW_REFGEN_PA);
	s->refgen_map_size = MI8_TPG_MAP_SPAN(MI8_RAW_REFGEN_PA, MI8_RAW_REFGEN_SIZE);
	s->refgen_map = ml_io_map_unmappable(base, s->refgen_map_size, VM_WIMG_IO);
	if (!s->refgen_map) {
		/* csiphy_map is still live; mark the partial set for the closer. */
		ml_io_unmap(s->csiphy_map, s->csiphy_map_size);
		s->csiphy_map = 0;
		return false;
	}
	s->refgen = s->refgen_map + (MI8_RAW_REFGEN_PA - base);
	s->maps_open = true;
	return true;
}

static void
mi8_raw_map_extra_close(struct mi8_raw_state *s)
{
	if (s->maps_open) {
		if (s->refgen_map) ml_io_unmap(s->refgen_map, s->refgen_map_size);
		if (s->csiphy_map) ml_io_unmap(s->csiphy_map, s->csiphy_map_size);
		s->refgen_map = s->csiphy_map = 0;
		s->maps_open = false;
	}
}

static bool
mi8_raw_csiphy_up(struct mi8_raw_state *s)
{
	s->rg_bias = rd(s->refgen + 0x08);
	s->rg_bg = rd(s->refgen + 0x14);
	if ((s->rg_bias & 7u) != 7u || (s->rg_bg & 6u) != 6u) {
		s->refgen_set = true;
		mi8_tpg_mmio_wr(s->refgen, 0x14, (s->rg_bg & ~6u) | 6u);
		mi8_tpg_mmio_wr(s->refgen, 0x08, 7u);
		delay(100);
	}
	mi8_tpg_mmio_wr(s->csiphy, 0x818, 2);
	say("mi8cam: raw CSIPHY0 version %02x%02x%02x%02x\n",
	    rd(s->csiphy + 0x8ec) & 0xff, rd(s->csiphy + 0x8e8) & 0xff,
	    rd(s->csiphy + 0x8e4) & 0xff, rd(s->csiphy + 0x8e0) & 0xff);
	mi8_tpg_mmio_wr(s->csiphy, 0x800, 1);
	delay(5000);
	mi8_tpg_mmio_wr(s->csiphy, 0x800, 0);
	mi8_tpg_mmio_wr(s->csiphy, 0x814, 0x80u | 0x01u | 0x04u | 0x10u | 0x40u);
	mi8_tpg_mmio_wr(s->csiphy, 0x818, 1);
	mi8_tpg_mmio_wr(s->csiphy, 0x81c, 2);
	mi8_tpg_mmio_wr(s->csiphy, 0x800, 0);
	for (unsigned i = 0; i < MI8_RAW_NLANES; i++) {
		mi8_tpg_mmio_wr(s->csiphy, mi8_raw_lanes[i].off,
		    mi8_raw_lanes[i].settle ? MI8_RAW_SETTLE : mi8_raw_lanes[i].val);
	}
	for (unsigned i = 11; i < 22; i++) {
		mi8_tpg_mmio_wr(s->csiphy, 0x800 + 4 * i, 0);
	}
	s->phy_on = true;
	say("mi8cam: raw CSIPHY0 lanes on settle=%u refgen=%#x/%#x\n",
	    MI8_RAW_SETTLE, rd(s->refgen + 0x08), rd(s->refgen + 0x14));
	return true;
}

static int
mi8_raw_blocks_up(struct mi8_raw_state *s, uint32_t iova)
{
	vm_offset_t vfe = s->hw.vfe, csid = s->hw.csid;
	s->blocks_touched = true;
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_IRQ_MASK0, 1u << 31);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_RESET_CMD, 0x3f9fu);
	bool vok = mi8_tpg_wait_set(vfe, MI8_TPG_VFE_IRQ_STATUS0, 1u << 31, 100000);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_IRQ_CLEAR0, ~0u);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_IRQ_CLEAR1, ~0u);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_IRQ_CMD, 1);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_TOP_CLEAR, 1);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_IRQ_CMD, 1);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_TOP_MASK, 1);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_IRQ_CMD, 1);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RST_STROBES, 0x1e);
	bool cok = mi8_tpg_wait_set(csid, MI8_TPG_CSID_TOP_STATUS, 1u, 100000);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_TOP_CLEAR, rd(csid + MI8_TPG_CSID_TOP_STATUS));
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_IRQ_CMD, 1);
	say("mi8cam: raw VFE0 reset %s CSID0 reset %s\n", vok ? "acked" : "NOT_ACKED", cok ? "done" : "NOT_DONE");
	if (!vok || !cok) return EIO;
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_IRQ_MASK0, ~0u);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_IRQ_MASK1, ~0u);
	for (unsigned i = 0; i < 3; i++) mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_BUS_MASK(i), ~0u);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RX_MASK, ~0u);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI_MASK, ~0u);
	mi8_tpg_mmio_wr(vfe, 0x226cu, (1u << 1) | (1u << 7));
	mi8_tpg_mmio_wr(vfe, 0x2080u, 0);
	mi8_tpg_mmio_wr(vfe, 0x200cu, 0xfffffu);
	mi8_tpg_mmio_wr(vfe, 0x211cu, 0);
	mi8_tpg_mmio_wr(vfe, 0x2084u, (1u << 24) - 1);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_WM(0x5c), 0xf);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_WM(0x1c), 0xff01);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_WM(0x20), 0);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_WM(0x24), 0);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_WM(0x28), 0xff01);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_WM(0x08), 1u | (1u << 1));
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_WM(0x14), iova);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_WM(0x58), MI8_RAW_FRAME);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_REG_UPDATE, 1u << 1);
	/* CSID0 RDI0: VC0 RAW10 payload-only, 4 lanes from PHY0. */
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x00),
	    1u | (1u << 1) | (1u << 2) | (0xfu << 12) | (0x2bu << 16));
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x04), 2);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x10), 1);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x0c), 0);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x18), 1);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x14), 0);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x28), 1);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x24), 0);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x30), 1);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x2c), 0);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x08), 0);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x00), rd(csid + MI8_TPG_CSID_RDI(0x00)) | (1u << 31));
	mi8_tpg_mmio_wr(csid, MI8_RAW_CSID_RX_CFG0, 3u | (0x3210u << 4) | (mi8_raw_profile->phy << 20));
	mi8_tpg_mmio_wr(csid, MI8_RAW_CSID_RX_CFG1, 1u | (1u << 6));
	mi8_tpg_mmio_wr(csid, MI8_RAW_CSID_CAP_HEADER, 1u | (1u << 1) | (0x2bu << 4));
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x08), 1);
	say("mi8cam: raw CSID0/IFE0 armed for %ux%u RAW10 iova=%#x bytes=%u\n", MI8_RAW_W, MI8_RAW_H, iova, MI8_RAW_FRAME);
	return 0;
}

static int
mi8_raw_sensor_up(struct mi8_raw_state *s)
{
	const vm_offset_t *pins = mi8_raw_profile->pins;
	static const unsigned supplies[] = { MI8_RAW_VANA, MI8_RAW_CUSTOM, MI8_RAW_VIO_AUX, MI8_RAW_VIO,
	    MI8_RAW_VDIG_AUX, MI8_RAW_VDIG };
	int error = EIO;
	s->bob = (struct mi8_cam_rail){ .name = "bobb1", .peripheral = 0x3a0, .mv = 3312, .mode = 2 };
	s->l22 = (struct mi8_cam_rail){ .name = "ldoa22", .peripheral = 0x155, .mv = 2864, .mode = 7 };
	for (unsigned i = 0; i < MI8_RAW_PIN_COUNT; i++) {
		if (!pins[i]) continue;
		if (!mi8_cam_pin_open(&s->pins[i], pins[i]) ||
		    (s->pins[i].config & (i <= MI8_RAW_SCL ? 0x23cu : 0x3cu))) {
			say("mi8cam: raw sensor pin %u unavailable/busy\n", i);
			goto fail;
		}
	}
	s->sensor_open = true;
	say("mi8cam: raw sensor %s pins opened\n", mi8_raw_profile->name);
	if (mi8_raw_profile->pm_gpio) {
		if (!mi8_cam_pmic_open_gpio(&s->pmic, mi8_raw_profile->pm_gpio)) {
			say("mi8cam: raw PM8998 GPIO%u unavailable\n", mi8_raw_profile->pm_gpio);
			(void)mi8_cam_pmic_close(&s->pmic);
			memset(&s->pmic, 0, sizeof(s->pmic));
			goto fail;
		}
		s->pmic_open = true;
	}
	s->changed[MI8_RAW_RESET] = true;
	if (!mi8_cam_output(&s->pins[MI8_RAW_RESET], false)) goto fail;
	mi8_cam_power_transaction = true;
	if ((mi8_raw_profile->sensor == 1 && !mi8_cam_rail_get(&s->l22)) || !mi8_cam_rail_get(&s->bob)) {
		say("mi8cam: raw L22 or bob rail failed\n");
		goto fail;
	}
	for (unsigned k = 0; k < sizeof(supplies) / sizeof(supplies[0]); k++) {
		unsigned i = supplies[k];
		if (!pins[i]) continue;
		s->changed[i] = true;
		if (!mi8_cam_output(&s->pins[i], true)) goto fail;
		delay(1000);
	}
	if (s->pmic_open && !mi8_cam_pmic_enable(&s->pmic)) goto fail;
	delay(1000);
	delay_for_interval(10, NSEC_PER_MSEC);
	if (!mi8_cam_output(&s->pins[MI8_RAW_RESET], true)) goto fail;
	delay_for_interval(12, NSEC_PER_MSEC);
	s->mclk_old_cmd = rd(s->hw.camcc + MI8_RAW_MCLK0_CMD);
	s->mclk_old_cfg = rd(s->hw.camcc + MI8_RAW_MCLK0_CFG);
	s->mclk_old_m = rd(s->hw.camcc + MI8_RAW_MCLK0_M);
	s->mclk_old_n = rd(s->hw.camcc + MI8_RAW_MCLK0_N);
	s->mclk_old_d = rd(s->hw.camcc + MI8_RAW_MCLK0_D);
	s->mclk_old_cbcr = rd(s->hw.camcc + MI8_RAW_MCLK0_CBCR);
	s->mclk_on = true;
	mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_M, 1);
	mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_N, 0xfe);
	mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_D, 0xfd);
	mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_CFG, 0x2113);
	mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_CMD, rd(s->hw.camcc + MI8_RAW_MCLK0_CMD) | MI8_TPG_RCG_UPDATE);
	if (!mi8_tpg_wait_clear(s->hw.camcc, MI8_RAW_MCLK0_CMD, MI8_TPG_RCG_UPDATE, 1000)) goto fail;
	mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_CBCR, rd(s->hw.camcc + MI8_RAW_MCLK0_CBCR) | MI8_TPG_CBCR_ENABLE);
	if (!mi8_tpg_wait_clear(s->hw.camcc, MI8_RAW_MCLK0_CBCR, MI8_TPG_CBCR_OFF, 1000)) goto fail;
	s->changed[MI8_RAW_MCLK] = true;
	wr(s->pins[MI8_RAW_MCLK].reg, (1u << 6) | (1u << 2));
	settle();
	if ((rd(s->pins[MI8_RAW_MCLK].reg) & 0x1fcu) != 0x44u) goto fail;
	delay_for_interval(10, NSEC_PER_MSEC);
	s->changed[MI8_RAW_SDA] = s->changed[MI8_RAW_SCL] = true;
	wr(s->pins[MI8_RAW_SDA].reg + 4, 0);
	wr(s->pins[MI8_RAW_SCL].reg + 4, 0);
	settle();
	s->sensor_powered = true;
	error = 0;
fail:
	if (error) {
		mi8_cam_power_transaction = false;
		say("mi8cam: raw sensor power failed result=%d\n", error);
	}
	return error;
}

static void
mi8_raw_sensor_down(struct mi8_raw_state *s)
{
	static const unsigned supplies[] = { MI8_RAW_VDIG, MI8_RAW_VDIG_AUX, MI8_RAW_VIO, MI8_RAW_VIO_AUX, MI8_RAW_CUSTOM, MI8_RAW_VANA };
	mi8_raw_af_down(s);
	if (s->stream_on) {
		(void)mi8_raw_write8(s, 0x0100, 0);
		delay_for_interval((uint32_t)MI8_RAW_STOP_MS, NSEC_PER_MSEC);
		s->stream_on = false;
	}
	if (s->changed[MI8_RAW_RESET]) (void)mi8_cam_output(&s->pins[MI8_RAW_RESET], false);
	if (s->sensor_powered || s->pmic_open) {
		delay(1000);
		if (s->pmic_open) {
			(void)mi8_cam_pmic_close(&s->pmic);
			s->pmic_open = false;
		}
	}
	bool any_supply = false;
	for (unsigned i = 0; i < sizeof(supplies) / sizeof(supplies[0]); i++) {
		if (s->changed[supplies[i]]) {
			(void)mi8_cam_output(&s->pins[supplies[i]], false);
			any_supply = true;
		}
	}
	if (any_supply || s->sensor_powered) delay(1000);
	(void)mi8_cam_rail_put(&s->bob);
	(void)mi8_cam_rail_put(&s->l22);
	s->sensor_powered = false;
	if (s->mclk_on) {
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_CBCR, s->mclk_old_cbcr);
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_M, s->mclk_old_m);
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_N, s->mclk_old_n);
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_D, s->mclk_old_d);
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_CFG, s->mclk_old_cfg);
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_CMD, rd(s->hw.camcc + MI8_RAW_MCLK0_CMD) | MI8_TPG_RCG_UPDATE);
		(void)mi8_tpg_wait_clear(s->hw.camcc, MI8_RAW_MCLK0_CMD, MI8_TPG_RCG_UPDATE, 1000);
		mi8_tpg_mmio_wr(s->hw.camcc, MI8_RAW_MCLK0_CMD, s->mclk_old_cmd);
		s->mclk_on = false;
	}
	mi8_cam_power_transaction = false;
	if (s->sensor_open) {
		for (unsigned i = 0; i < MI8_RAW_PIN_COUNT; i++) {
			if (s->pins[i].page) {
				(void)mi8_cam_pin_close(&s->pins[i], s->changed[i]);
				s->pins[i].page = 0;
			}
		}
		s->sensor_open = false;
	}
}

static int
mi8_raw_stream_up(struct mi8_raw_state *s)
{
	unsigned bad = 0;
	if (mi8_raw_profile->sequence_count < 4) {
		say("mi8cam: raw no sensor sequence loaded\n");
		return ENOENT;
	}
	for (unsigned i = 0; i < mi8_raw_profile->sequence_count; i++) {
		const struct mi8_raw_seq *q = &mi8_raw_profile->sequence[i];
		if (q->op == 2) {
			delay((unsigned)(q->val > 100000 ? 100000 : q->val));
			continue;
		}
		uint8_t b[2] = { (uint8_t)(q->op == 1 ? q->val >> 8 : q->val), (uint8_t)q->val };
		if (!mi8_raw_i2c_write(&s->pins[MI8_RAW_SDA], &s->pins[MI8_RAW_SCL], (uint8_t)mi8_raw_profile->address,
		    q->reg, q->op == 1 ? b : &b[1], q->op == 1 ? 2 : 1)) {
			bad++;
		}
	}
	int m0 = mi8_raw_read8(s, 0x0112), m1 = mi8_raw_read8(s, 0x0114);
	say("mi8cam: raw sequence records=%u bad=%u 0112=%#x 0114=%#x\n",
	    mi8_raw_profile->sequence_count, bad, m0, m1);
	if (bad) return EIO;
	if (!mi8_raw_write8(s, 0x0340, MI8_RAW_FLL >> 8) || !mi8_raw_write8(s, 0x0341, MI8_RAW_FLL & 0xff)) {
		say("mi8cam: raw sensor frame-length write failed\n");
		return EIO;
	}
	int fh = mi8_raw_read8(s, 0x0340), fl = mi8_raw_read8(s, 0x0341);
	int ea = mi8_raw_read8(s, 0x0202), eb = mi8_raw_read8(s, 0x0203);
	say("mi8cam: raw frame_len=%#x%02x exposure=%#x%02x (want %x)\n",
	    fh & 0xff, fl & 0xff, ea & 0xff, eb & 0xff, MI8_RAW_FLL);
	if (fh != (MI8_RAW_FLL >> 8) || fl != (MI8_RAW_FLL & 0xff)) return EIO;
	/* Refuse to stream unexpected geometry before exposing the DMA window. */
	if (mi8_raw_read8(s, 0x034c) != (MI8_RAW_W >> 8) || mi8_raw_read8(s, 0x034d) != (MI8_RAW_W & 0xff) ||
	    mi8_raw_read8(s, 0x034e) != (MI8_RAW_H >> 8) || mi8_raw_read8(s, 0x034f) != (MI8_RAW_H & 0xff)) return EIO;
	if (!mi8_raw_write8(s, 0x0100, 1)) {
		say("mi8cam: raw sensor stream-on NACK\n");
		return EIO;
	}
	s->stream_on = true;
	if (mi8_raw_dev_ae_enabled) {
		if (ea >= 0 && eb >= 0) mi8_raw_dev_lines = (ea << 8) | eb;
		mi8_raw_dev_frame_lines = MI8_RAW_FLL;
	}
	say("mi8cam: raw sensor streaming %s\n", mi8_raw_profile->name);
	return 0;
}

static void
mi8_raw_blocks_down(struct mi8_raw_state *s)
{
	vm_offset_t vfe = s->hw.vfe, csid = s->hw.csid;
	if (!s->blocks_touched) return;
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI(0x08), 0);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_WM(0x08), 0);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_REG_UPDATE, 1u << 1);
	delay(2000);
	say("mi8cam: raw stop VFE irq=%#x/%#x viol=%#x bus=%#x/%#x/%#x CSID top=%#x rx=%#x rdi0=%#x\n",
	    rd(vfe + MI8_TPG_VFE_IRQ_STATUS0), rd(vfe + MI8_TPG_VFE_IRQ_STATUS1),
	    rd(vfe + MI8_TPG_VFE_VIOLATION), rd(vfe + MI8_TPG_VFE_BUS_STATUS(0)),
	    rd(vfe + MI8_TPG_VFE_BUS_STATUS(1)), rd(vfe + MI8_TPG_VFE_BUS_STATUS(2)),
	    rd(csid + MI8_TPG_CSID_TOP_STATUS), rd(csid + MI8_TPG_CSID_RX_STATUS),
	    rd(csid + MI8_TPG_CSID_RDI_STATUS));
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_IRQ_MASK0, 1u << 31);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_RESET_CMD, 0x3f9fu);
	(void)mi8_tpg_wait_set(vfe, MI8_TPG_VFE_IRQ_STATUS0, 1u << 31, 100000);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_IRQ_CLEAR0, ~0u);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_IRQ_CLEAR1, ~0u);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_IRQ_CMD, 1);
	for (unsigned i = 0; i < 3; i++) mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_BUS_CLEAR(i), ~0u);
	mi8_tpg_mmio_wr(vfe, MI8_TPG_VFE_BUS_CLEAR_ALL, 1);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RST_STROBES, 0x1e);
	(void)mi8_tpg_wait_set(csid, MI8_TPG_CSID_TOP_STATUS, 1u, 100000);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RX_CLEAR, ~0u);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_RDI_CLEAR, ~0u);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_TOP_CLEAR, ~0u);
	mi8_tpg_mmio_wr(csid, MI8_TPG_CSID_IRQ_CMD, 1);
}

static void
mi8_raw_scan(struct mi8_raw_state *s)
{
	const uint8_t *b = (const uint8_t *)s->buffer;
	uint32_t fnv = 2166136261u;
	memset(&mi8_raw_last, 0, sizeof(mi8_raw_last));
	for (size_t i = 0; i < MI8_RAW_FRAME; i++) {
		if (b[i] != MI8_RAW_FILL) mi8_raw_last.changed++;
		fnv = (fnv ^ b[i]) * 16777619u;
	}
	for (size_t i = MI8_RAW_FRAME; i < MI8_RAW_BUF; i++) {
		if (b[i] != MI8_RAW_FILL) mi8_raw_last.guard_changed++;
	}
	mi8_raw_last.fnv = fnv;
	const unsigned rows[] = { 0, MI8_RAW_H / 4, MI8_RAW_H / 2, 3 * MI8_RAW_H / 4, MI8_RAW_H - 1 };
	for (unsigned r = 0; r < 5; r++) {
		const uint8_t *p = b + (size_t)rows[r] * MI8_RAW_STRIDE;
		uint64_t sum = 0;
		for (unsigned x = 0; x < MI8_RAW_STRIDE; x++) sum += p[x];
		mi8_raw_last.rows_mean[r] = (unsigned)(sum / MI8_RAW_STRIDE);
	}
	say("mi8cam: raw frame changed=%u/%u guard_changed=%u fnv=%#x\n",
	    mi8_raw_last.changed, MI8_RAW_FRAME, mi8_raw_last.guard_changed, mi8_raw_last.fnv);
	say("mi8cam: raw row byte means %u %u %u %u %u first=%02x %02x %02x %02x %02x\n",
	    mi8_raw_last.rows_mean[0], mi8_raw_last.rows_mean[1], mi8_raw_last.rows_mean[2],
	    mi8_raw_last.rows_mean[3], mi8_raw_last.rows_mean[4], b[0], b[1], b[2], b[3], b[4]);
}

static int
mi8_raw_continuous_capture(void)
{
	struct mi8_raw_state st;
	struct mi8_tpg_fault fault;
	int error = 0, result;
	bool hw_open = false, smmu_active = false;
	uint32_t wanted = MI8_RAW_STREAM_FRAMES;
	uint64_t first_ns = 0, last_ns = 0, min_gap = ~0ull, max_gap = 0;
	unsigned frames = 0, current = 0;
	vm_size_t slot_bytes;

	memset(&st, 0, sizeof(st));
	memset(&mi8_raw_last, 0, sizeof(mi8_raw_last));
	if (!mi8_raw_dev_mode) {
		uint32_t sensor = 1;
		(void)PE_parse_boot_argn("mi8_camera_sensor", &sensor, sizeof(sensor));
		if (!mi8_raw_select_sensor(sensor)) return ENOENT;
	}
	(void)PE_parse_boot_argn("mi8_camera_frames", &wanted, sizeof(wanted));
	if (wanted < MI8_RAW_STREAM_BUFS) wanted = MI8_RAW_STREAM_BUFS;
	if (mi8_raw_dev_mode) wanted = 1000000; else if (wanted > 300) wanted = 300;
	slot_bytes = round_page(MI8_RAW_BUF);
	st.buffer_size = slot_bytes * MI8_RAW_STREAM_BUFS;
	if (mi8_raw_profile->sequence_count < 4) return ENOENT;
	say("mi8cam: raw stream protocol 1 %s three buffers, requested_frames=%u\n", mi8_raw_profile->name, wanted);
	if (kmem_alloc(kernel_map, &st.buffer, st.buffer_size, KMA_DATA | KMA_ZERO,
	    VM_KERN_MEMORY_IOKIT) != KERN_SUCCESS) {
		say("mi8cam: raw stream no memory for %u buffers\n", MI8_RAW_STREAM_BUFS);
		return ENOMEM;
	}
	memset((void *)st.buffer, MI8_RAW_FILL, st.buffer_size);
	mi8_tpg_cache_sync((const void *)st.buffer, st.buffer_size);
	if (mi8_tpg_hw_open(&st.hw) != 0) {
		error = EIO;
		goto out;
	}
	hw_open = true;
	if (!mi8_raw_map_extra(&st)) {
		error = EIO;
		goto out;
	}
	st.clocks_up = true;
	error = mi8_raw_clocks_up(&st);
	if (error) goto out;
	error = mi8_tpg_smmu_setup(&st.smmu, st.buffer, (uint32_t)st.buffer_size);
	if (error) goto out;
	smmu_active = true;
	if (!mi8_raw_csiphy_up(&st)) {
		error = EIO;
		goto out;
	}
	error = mi8_raw_blocks_up(&st, MI8_RAW_IOVA);
	if (error) goto out;
	error = mi8_raw_sensor_up(&st);
	if (error) goto out;
	{
		uint8_t id[2] = { 0, 0 };
		if (!mi8_cam_read(&st.pins[MI8_RAW_SDA], &st.pins[MI8_RAW_SCL], (uint8_t)mi8_raw_profile->address,
		    (uint16_t)mi8_raw_profile->id_reg, id, 2) || (((unsigned)id[0] << 8) | id[1]) != mi8_raw_profile->id) {
			error = EIO;
			goto out;
		}
		say("mi8cam: raw stream %s ID=%#06x\n", mi8_raw_profile->name, ((unsigned)id[0] << 8) | id[1]);
	}
	if (mi8_raw_dev_mode) {
		uint32_t af = 1;
		(void)PE_parse_boot_argn("mi8_camera_af", &af, sizeof(af));
		if (af) mi8_raw_af_up(&st);
	}
	error = mi8_raw_stream_up(&st);
	if (error) goto out;
	if (mi8_raw_dev_mode && !mi8_raw_dev_ae_enabled &&
	    !mi8_raw_dev_program_exposure(&st, mi8_raw_dev_lines, mi8_raw_dev_gain, mi8_raw_dev_frame_lines)) {
		error = EIO;
		goto out;
	}
	for (frames = 0; frames < wanted; frames++) {
		if (mi8_raw_dev_mode && mi8_raw_dev_stop) break;
		if (!mi8_tpg_wait_set(st.hw.vfe, MI8_TPG_VFE_BUS_STATUS(1), 1u,
		    MI8_RAW_NATIVE ? 400000u : 100000u)) {
			say("mi8cam: raw stream frame %u timeout cur=%u\n", frames, current);
			error = ETIMEDOUT;
			break;
		}
		uint64_t ns = 0;
		uint64_t frame_time = mach_absolute_time();
		absolutetime_to_nanoseconds(frame_time, &ns);
		if (frames == 0) {
			first_ns = ns;
		} else {
			uint64_t gap = ns - last_ns;
			if (gap < min_gap) min_gap = gap;
			if (gap > max_gap) max_gap = gap;
		}
		last_ns = ns;
		mi8_raw_last.slot_done[current] = true;
		unsigned next = (current + 1) % MI8_RAW_STREAM_BUFS;
		if (mi8_raw_dev_mode) {
			lck_mtx_lock(&mi8_raw_frame_lock);
			mi8_raw_dev_base = st.buffer;
			mi8_raw_dev_slot_bytes = slot_bytes;
			mi8_raw_dev_slot = current;
			mi8_raw_dev_focus = st.af_ready ? st.lens : UINT32_MAX;
			mi8_raw_dev_frame_time = frame_time;
			mi8_raw_dev_frame_exposure = mi8_raw_dev_lines;
			mi8_raw_dev_frame_gain = mi8_raw_dev_gain;
			mi8_raw_dev_frame_length = mi8_raw_dev_frame_lines;
			mi8_raw_dev_seq = frames + 1;
			mi8_raw_dev_active = true;
			/* A reader pins its slot until uiomove completes; the third slot
			 * remains available to the IFE even if the user copy is slow. */
			if (next == mi8_raw_dev_read_slot) next = (next + 1) % MI8_RAW_STREAM_BUFS;
			lck_mtx_unlock(&mi8_raw_frame_lock);
			wakeup(&mi8_raw_dev_seq);
		}
		current = next;
		mi8_tpg_mmio_wr(st.hw.vfe, MI8_TPG_VFE_WM(0x14),
		    MI8_RAW_IOVA + current * (uint32_t)slot_bytes);
		mi8_tpg_mmio_wr(st.hw.vfe, MI8_TPG_VFE_BUS_CLEAR(1), 1u);
		mi8_tpg_mmio_wr(st.hw.vfe, MI8_TPG_VFE_BUS_CLEAR_ALL, 1);
		if (mi8_raw_dev_mode) {
			uint64_t exposure = __atomic_exchange_n(&mi8_raw_pending_exposure, 0, __ATOMIC_ACQ_REL);
			if (exposure && mi8_raw_dev_ae_enabled) {
				(void)mi8_raw_dev_program_exposure(&st, exposure & 0xffffu,
				    (exposure >> 16) & 0xffffu, (exposure >> 32) & 0xffffu);
			}
			uint32_t target = __atomic_exchange_n(&mi8_raw_pending_focus, UINT32_MAX, __ATOMIC_ACQ_REL);
			if (target != UINT32_MAX && st.af_ready && !mi8_raw_af_move(&st, target)) {
				say("mi8cam: AK7372 focus write failed target=%u last=%u\n", target, st.lens);
				mi8_raw_af_down(&st);
			}
		}
	}
	mi8_tpg_smmu_fault_read(&st.smmu, &fault);
	say("mi8cam: raw stream frames=%u/%u min_gap_us=%llu max_gap_us=%llu total_us=%llu\n",
	    frames, wanted, (unsigned long long)(min_gap == ~0ull ? 0 : min_gap / 1000),
	    (unsigned long long)(max_gap / 1000),
	    (unsigned long long)((last_ns > first_ns ? last_ns - first_ns : 0) / 1000));
	say("mi8cam: raw stream SMMU fsr=%#x far=%#llx gfsr=%#x stream=%#x\n",
	    fault.fsr, (unsigned long long)fault.far, fault.gfsr, fault.sgfsynr1);
	if ((fault.fsr & ~MI8_TPG_SMMU_FSR_IDLE) || fault.gfsr) error = EIO;

out:
	if (mi8_raw_dev_mode) {
		lck_mtx_lock(&mi8_raw_frame_lock);
		mi8_raw_dev_active = false;
		while (mi8_raw_dev_read_slot != MI8_RAW_STREAM_BUFS) {
			(void)msleep(&mi8_raw_dev_read_slot, &mi8_raw_frame_lock, PZERO, "mi8raw-drain", NULL);
		}
		lck_mtx_unlock(&mi8_raw_frame_lock);
		wakeup(&mi8_raw_dev_seq);
	}
	if (st.stream_on) {
		(void)mi8_raw_write8(&st, 0x0100, 0);
		delay_for_interval((uint32_t)MI8_RAW_STOP_MS, NSEC_PER_MSEC);
		st.stream_on = false;
	}
	if (st.blocks_touched) mi8_raw_blocks_down(&st);
	mi8_raw_sensor_down(&st);
	if (st.phy_on) {
		mi8_tpg_mmio_wr(st.csiphy, 0x814, 0);
		mi8_tpg_mmio_wr(st.csiphy, 0x818, 0);
		mi8_tpg_mmio_wr(st.csiphy, 0x800, 1);
		delay(1000);
		mi8_tpg_mmio_wr(st.csiphy, 0x800, 0);
		st.phy_on = false;
	}
	if (st.clocks_up) mi8_raw_clocks_down(&st);
	if (st.refgen_set && st.maps_open) {
		mi8_tpg_mmio_wr(st.refgen, 0x08, st.rg_bias);
		mi8_tpg_mmio_wr(st.refgen, 0x14, st.rg_bg);
	}
	if (smmu_active || st.smmu.lock_held || st.smmu.mapped) {
		if (mi8_tpg_smmu_stop(&st.smmu) != 0) error = EIO;
	}
	if (!st.smmu.safe || st.smmu.retained) error = EIO;
	if (st.maps_open) mi8_raw_map_extra_close(&st);
	if (hw_open) mi8_tpg_hw_close(&st.hw);
	if (st.smmu.stopped && st.smmu.safe) {
		mi8_tpg_cache_sync((const void *)st.buffer, st.buffer_size);
		mi8_raw_last.stream_frames = frames;
		mi8_raw_last.total_us = (last_ns > first_ns ? last_ns - first_ns : 0) / 1000;
		mi8_raw_last.min_gap_us = (min_gap == ~0ull ? 0 : min_gap) / 1000;
		mi8_raw_last.max_gap_us = max_gap / 1000;
		for (unsigned slot = 0; slot < MI8_RAW_STREAM_BUFS; slot++) {
			const uint8_t *b = (const uint8_t *)st.buffer + (size_t)slot * slot_bytes;
			uint32_t fnv = 2166136261u;
			for (size_t i = 0; i < MI8_RAW_FRAME; i++) {
				if (b[i] != MI8_RAW_FILL) mi8_raw_last.slot_changed[slot]++;
				fnv = (fnv ^ b[i]) * 16777619u;
			}
			for (size_t i = MI8_RAW_FRAME; i < MI8_RAW_BUF; i++) {
				if (b[i] != MI8_RAW_FILL) mi8_raw_last.slot_guard[slot]++;
			}
			mi8_raw_last.slot_fnv[slot] = fnv;
			const unsigned rows[] = { 0, MI8_RAW_H / 4, MI8_RAW_H / 2, 3 * MI8_RAW_H / 4, MI8_RAW_H - 1 };
			for (unsigned r = 0; r < 5; r++) {
				const uint8_t *p = b + (size_t)rows[r] * MI8_RAW_STRIDE;
				uint64_t sum = 0;
				for (unsigned x = 0; x < MI8_RAW_STRIDE; x++) sum += p[x];
				mi8_raw_last.slot_rows[slot][r] = (unsigned)(sum / MI8_RAW_STRIDE);
			}
			say("mi8cam: raw stream slot=%u done=%u changed=%u guard=%u fnv=%#x rows=%u/%u/%u/%u/%u\n",
			    slot, mi8_raw_last.slot_done[slot], mi8_raw_last.slot_changed[slot],
			    mi8_raw_last.slot_guard[slot], fnv,
			    mi8_raw_last.slot_rows[slot][0], mi8_raw_last.slot_rows[slot][1],
			    mi8_raw_last.slot_rows[slot][2], mi8_raw_last.slot_rows[slot][3],
			    mi8_raw_last.slot_rows[slot][4]);
			if (mi8_raw_last.slot_changed[slot] == 0 || mi8_raw_last.slot_guard[slot] != 0) error = EIO;
		}
		mi8_raw_last.frame_done = frames >= wanted;
	}
	if (frames < wanted && error == 0 && !(mi8_raw_dev_mode && mi8_raw_dev_stop)) error = EIO;
	result = error;
	if (!st.smmu.retained) kmem_free(kernel_map, st.buffer, st.buffer_size);
	else say("mi8cam: raw stream retaining buffer after unconfirmed SMMU teardown\n");
	say("mi8cam: raw stream result=%d frames=%u/%u frame_done=%u slots=%u/%u/%u\n",
	    result, frames, wanted, mi8_raw_last.frame_done, mi8_raw_last.slot_done[0],
	    mi8_raw_last.slot_done[1], mi8_raw_last.slot_done[2]);
	return result;
}

static int
mi8_raw_capture(void)
{
	struct mi8_raw_state st;
	struct mi8_tpg_fault fault;
	int result = EIO, error = 0;
	bool hw_open = false, smmu_active = false, done = false;
	memset(&st, 0, sizeof(st));
	memset(&mi8_raw_last, 0, sizeof(mi8_raw_last));
	uint32_t sensor = 1;
	(void)PE_parse_boot_argn("mi8_camera_sensor", &sensor, sizeof(sensor));
	if (!mi8_raw_select_sensor(sensor)) return ENOENT;
	st.buffer_size = round_page(MI8_RAW_BUF);
	if (mi8_raw_profile->sequence_count < 4) return ENOENT;
	say("mi8cam: raw protocol 1 %s %ux%u RAW10; no provider\n", mi8_raw_profile->name, MI8_RAW_W, MI8_RAW_H);
	if (kmem_alloc(kernel_map, &st.buffer, st.buffer_size, KMA_DATA | KMA_ZERO,
	    VM_KERN_MEMORY_IOKIT) != KERN_SUCCESS) {
		say("mi8cam: raw no frame buffer memory\n");
		return ENOMEM;
	}
	memset((void *)st.buffer, MI8_RAW_FILL, st.buffer_size);
	mi8_tpg_cache_sync((const void *)st.buffer, st.buffer_size);
	if (mi8_tpg_hw_open(&st.hw) != 0) {
		say("mi8cam: raw GCC/CAMCC/VFE/CSID mapping or AHB check failed\n");
		error = EIO;
		goto out;
	}
	hw_open = true;
	if (!mi8_raw_map_extra(&st)) {
		say("mi8cam: raw CSIPHY/reference mapping failed\n");
		error = EIO;
		goto out;
	}
	/* Mark before the call: a partial clock setup still needs its undo. */
	st.clocks_up = true;
	error = mi8_raw_clocks_up(&st);
	if (error) goto out;
	error = mi8_tpg_smmu_setup(&st.smmu, st.buffer, (uint32_t)st.buffer_size);
	if (error) goto out;
	smmu_active = true;
	if (!mi8_raw_csiphy_up(&st)) {
		error = EIO;
		goto out;
	}
	error = mi8_raw_blocks_up(&st, MI8_RAW_IOVA);
	if (error) goto out;
	error = mi8_raw_sensor_up(&st);
	if (error) goto out;
	{
		uint8_t id[2] = { 0, 0 };
		if (!mi8_cam_read(&st.pins[MI8_RAW_SDA], &st.pins[MI8_RAW_SCL], (uint8_t)mi8_raw_profile->address,
		    (uint16_t)mi8_raw_profile->id_reg, id, 2)) {
			say("mi8cam: raw sensor ID read NACK\n");
			error = EIO;
			goto out;
		}
		say("mi8cam: raw %s ID=%#06x\n", mi8_raw_profile->name, ((unsigned)id[0] << 8) | id[1]);
		if ((((unsigned)id[0] << 8) | id[1]) != mi8_raw_profile->id) {
			error = ENODEV;
			goto out;
		}
	}
	error = mi8_raw_stream_up(&st);
	if (error) goto out;
	done = mi8_tpg_wait_set(st.hw.vfe, MI8_TPG_VFE_BUS_STATUS(1), 1u, 1000000);
	mi8_raw_last.frame_done = done;
	say("mi8cam: raw WM0 %s\n", done ? "BUF_DONE" : "NO_BUF_DONE");
	mi8_tpg_smmu_fault_read(&st.smmu, &fault);
	say("mi8cam: raw SMMU fsr=%#x far=%#llx gfsr=%#x stream=%#x\n",
	    fault.fsr, (unsigned long long)fault.far, fault.gfsr, fault.sgfsynr1);
	if (!done || (fault.fsr & ~MI8_TPG_SMMU_FSR_IDLE) || fault.gfsr) error = EIO;

out:
	if (st.stream_on) {
		(void)mi8_raw_write8(&st, 0x0100, 0);
		delay_for_interval((uint32_t)MI8_RAW_STOP_MS, NSEC_PER_MSEC);
		st.stream_on = false;
	}
	if (st.blocks_touched) mi8_raw_blocks_down(&st);
	mi8_raw_sensor_down(&st);
	if (st.phy_on) {
		mi8_tpg_mmio_wr(st.csiphy, 0x814, 0);
		mi8_tpg_mmio_wr(st.csiphy, 0x818, 0);
		mi8_tpg_mmio_wr(st.csiphy, 0x800, 1);
		delay(1000);
		mi8_tpg_mmio_wr(st.csiphy, 0x800, 0);
		st.phy_on = false;
	}
	if (st.clocks_up) mi8_raw_clocks_down(&st);
	if (st.refgen_set && st.maps_open) {
		mi8_tpg_mmio_wr(st.refgen, 0x08, st.rg_bias);
		mi8_tpg_mmio_wr(st.refgen, 0x14, st.rg_bg);
	}
	if (smmu_active || st.smmu.lock_held || st.smmu.mapped) {
		if (mi8_tpg_smmu_stop(&st.smmu) != 0) error = EIO;
	}
	if (!st.smmu.safe || st.smmu.retained) error = EIO;
	if (st.maps_open) mi8_raw_map_extra_close(&st);
	if (hw_open) mi8_tpg_hw_close(&st.hw);
	if (st.smmu.stopped && st.smmu.safe) {
		mi8_tpg_cache_sync((const void *)st.buffer, st.buffer_size);
		mi8_raw_scan(&st);
		mi8_raw_last.frame_done = done; /* scan zero-initializes its statistics */
	}
	if (mi8_raw_last.changed == 0 || mi8_raw_last.guard_changed != 0) error = EIO;
	result = error;
	if (!st.smmu.retained) {
		kmem_free(kernel_map, st.buffer, st.buffer_size);
	} else {
		say("mi8cam: raw retaining buffer/tables after unconfirmed SMMU teardown\n");
	}
	say("mi8cam: raw result=%d frame_done=%u changed=%u guard=%u fnv=%#x\n",
	    result, mi8_raw_last.frame_done, mi8_raw_last.changed,
	    mi8_raw_last.guard_changed, mi8_raw_last.fnv);
	return result;
}

/* ---- stage 7: minimal RWFRAME1 userspace endpoint over the same session ---- */

static void
mi8_raw_dev_thread(void *arg, __unused wait_result_t result)
{
	int error;
	(void)arg;
	/* Allow the selected FigCapture stream to request its physical sensor
	 * immediately after open, before any pin, rail or DMA setup. */
	lck_mtx_lock(&mi8_raw_frame_lock);
	if (!mi8_raw_requested_sensor) {
		struct timespec wait = { 0, 200 * NSEC_PER_MSEC };
		(void)msleep(&mi8_raw_requested_sensor, &mi8_raw_frame_lock, PZERO, "mi8raw-select", &wait);
	}
	uint32_t sensor = mi8_raw_requested_sensor;
	if (!sensor) {
		sensor = 1;
		(void)PE_parse_boot_argn("mi8_camera_sensor", &sensor, sizeof(sensor));
	}
	mi8_raw_sensor_selected = true;
	bool selected = mi8_raw_select_sensor(sensor);
	mi8_raw_dev_header_sensor = selected ? sensor : 0;
	mi8_raw_dev_frame_lines = MI8_RAW_FLL;
	lck_mtx_unlock(&mi8_raw_frame_lock);
	if (!selected) {
		error = ENOENT;
		goto finished;
	}
	{
		uint32_t ae = 1, sl = MI8_RAW_FLL - 8, sg = 448, sf = MI8_RAW_FLL;
		(void)PE_parse_boot_argn("mi8_camera_ae", &ae, sizeof(ae));
		(void)PE_parse_boot_argn("mi8_camera_static_lines", &sl, sizeof(sl));
		(void)PE_parse_boot_argn("mi8_camera_static_gain", &sg, sizeof(sg));
		(void)PE_parse_boot_argn("mi8_camera_static_fll", &sf, sizeof(sf));
		mi8_raw_dev_ae_enabled = ae != 0;
		if (!mi8_raw_dev_ae_enabled) {
			mi8_raw_dev_lines = sl; mi8_raw_dev_gain = sg; mi8_raw_dev_frame_lines = sf;
		}
		say("mi8cam: camdev session start ae=%s\n", mi8_raw_dev_ae_enabled ? "dynamic" : "static");
	}
	error = mi8_raw_continuous_capture();
finished:
	say("mi8cam: camdev session end result=%d\n", error);
	mi8_raw_dev_active = false;
	mi8_raw_dev_running = 0;
	mi8_raw_dev_mode = 0;
	wakeup(&mi8_raw_dev_seq);
	thread_terminate(current_thread());
}

static int
mi8_raw_dev_open(__unused dev_t dev, __unused int flags, __unused int type, __unused struct proc *p)
{
	thread_t thread;
	int error;
	lck_mtx_lock(&mi8_raw_frame_lock);
	if (mi8_raw_dev_running || mi8_raw_dev_threads) {
		lck_mtx_unlock(&mi8_raw_frame_lock);
		return EBUSY;
	}
	mi8_raw_dev_mode = 1;
	mi8_raw_dev_stop = 0;
	mi8_raw_dev_seq = 0;
	mi8_raw_dev_active = false;
	mi8_raw_dev_read_slot = MI8_RAW_STREAM_BUFS;
	mi8_raw_dev_running = 1;
	mi8_raw_dev_threads = 1;
	mi8_raw_dev_given = 0;
	mi8_raw_dev_header_sensor = 1;
	mi8_raw_requested_sensor = 0;
	mi8_raw_sensor_selected = false;
	__atomic_store_n(&mi8_raw_pending_exposure, 0, __ATOMIC_RELEASE);
	__atomic_store_n(&mi8_raw_pending_focus, UINT32_MAX, __ATOMIC_RELEASE);
	mi8_raw_dev_focus = UINT32_MAX;
	mi8_raw_dev_lines = 1214; mi8_raw_dev_gain = 32; mi8_raw_dev_frame_lines = MI8_MAIN_FLL;
	lck_mtx_unlock(&mi8_raw_frame_lock);
	error = kernel_thread_start(mi8_raw_dev_thread, NULL, &thread);
	if (error != KERN_SUCCESS) {
		lck_mtx_lock(&mi8_raw_frame_lock);
		mi8_raw_dev_mode = 0;
		mi8_raw_dev_running = 0;
		mi8_raw_dev_threads = 0;
		lck_mtx_unlock(&mi8_raw_frame_lock);
		say("mi8cam: camdev thread start failed %d\n", error);
		return EAGAIN;
	}
	thread_deallocate(thread);
	return 0;
}

static int
mi8_raw_dev_close(__unused dev_t dev, __unused int flags, __unused int type, __unused struct proc *p)
{
	mi8_raw_dev_stop = 1;
	wakeup(&mi8_raw_requested_sensor);
	wakeup(&mi8_raw_dev_seq);
	for (unsigned i = 0; i < 100 && mi8_raw_dev_running; i++) {
		(void)tsleep(&mi8_raw_dev_seq, PZERO, "mi8raw-close", 100);
	}
	lck_mtx_lock(&mi8_raw_frame_lock);
	mi8_raw_dev_threads = 0;
	lck_mtx_unlock(&mi8_raw_frame_lock);
	return 0;
}

static int
mi8_raw_dev_read(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	struct mi8_raw_rwframe f;
	uint64_t seq;
	vm_offset_t frame_address = 0;
	int error = 0;
	unsigned waited = 0;
	if (!mi8_raw_dev_mode && !mi8_raw_dev_running) return ENXIO;
	for (;;) {
		if (!mi8_raw_dev_running) return EIO;
		if (mi8_raw_dev_active && mi8_raw_dev_seq > mi8_raw_dev_given) break;
		if (++waited > 40) return EAGAIN;
		(void)tsleep(&mi8_raw_dev_seq, PZERO, "mi8raw-read", 100);
	}
	/* Reserve the DMA slot instead of allocating and copying a second 15 MiB
	 * buffer. The capture worker skips the reserved slot and drains the reader
	 * before releasing the DMA allocation. */
	lck_mtx_lock(&mi8_raw_frame_lock);
	if (!mi8_raw_dev_active || mi8_raw_dev_seq <= mi8_raw_dev_given) {
		lck_mtx_unlock(&mi8_raw_frame_lock);
		return EAGAIN;
	}
	if (mi8_raw_dev_read_slot != MI8_RAW_STREAM_BUFS) {
		lck_mtx_unlock(&mi8_raw_frame_lock);
		return EBUSY;
	}
	seq = mi8_raw_dev_seq;
	memset(&f, 0, sizeof(f));
	memcpy(f.magic, "RWFRAME1", 8);
	f.header_bytes = sizeof(f);
	f.width = MI8_RAW_W; f.height = MI8_RAW_H; f.stride = MI8_RAW_STRIDE;
	f.format = 1; f.bayer = mi8_raw_profile->bayer; f.black = 64;
	f.sequence = seq; f.time = mi8_raw_dev_frame_time;
	f.exposure_lines = mi8_raw_dev_frame_exposure; f.line_ns = MI8_RAW_LINE_NS;
	f.gain = mi8_raw_dev_frame_gain; f.gain_unity = 32; f.gain_max = mi8_raw_profile->smia_gain ? 512 : 480;
	f.frame_lines = mi8_raw_dev_frame_length; f.frame_lines_min = MI8_RAW_FLL; f.frame_lines_max = MI8_RAW_FLL_MAX; f.margin = 8;
	f.sensor = mi8_raw_dev_header_sensor;
	f.focus = mi8_raw_dev_focus;
	if ((size_t)uio_resid(uio) > sizeof(f)) {
		mi8_raw_dev_read_slot = mi8_raw_dev_slot;
		frame_address = mi8_raw_dev_base + (uint64_t)mi8_raw_dev_read_slot * mi8_raw_dev_slot_bytes;
		mi8_raw_dev_given = seq;
	}
	lck_mtx_unlock(&mi8_raw_frame_lock);
	error = uiomove((caddr_t)&f, (int)MIN(sizeof(f), (size_t)uio_resid(uio)), uio);
	if (frame_address) {
		if (!error && uio_resid(uio) > 0) {
			unsigned length = (unsigned)MIN((vm_size_t)MI8_RAW_FRAME, (size_t)uio_resid(uio));
			uint64_t began = mach_absolute_time();
			mi8_tpg_cache_sync((const void *)frame_address, length);
			uint64_t coherent = mach_absolute_time();
			error = uiomove((caddr_t)frame_address, (int)length, uio);
			if (seq <= 3 || seq % 300 == 0) {
				uint64_t cache_ns, copy_ns;
				absolutetime_to_nanoseconds(coherent - began, &cache_ns);
				absolutetime_to_nanoseconds(mach_absolute_time() - coherent, &copy_ns);
				say("mi8cam: RAW RAM read seq=%llu bytes=%u cache_us=%llu copy_us=%llu\n", seq, length, cache_ns / 1000, copy_ns / 1000);
			}
		}
		lck_mtx_lock(&mi8_raw_frame_lock);
		mi8_raw_dev_read_slot = MI8_RAW_STREAM_BUFS;
		lck_mtx_unlock(&mi8_raw_frame_lock);
		wakeup(&mi8_raw_dev_read_slot);
	}
	return error;
}

static int
mi8_raw_dev_write(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	struct { uint32_t command, bytes, a, b, c, d; } c;
	if ((size_t)uio_resid(uio) < sizeof(c)) return EINVAL;
	int error = uiomove((caddr_t)&c, sizeof(c), uio);
	if (error) return error;
	if (c.command == 2) {
		/* Optional USB RAM readback, equivalent to the reference camera's
		 * KEEP interface. The exported record retains the exact RWFRAME1
		 * metadata and raw payload which the application saw. */
		if (!mi8_raw_keep) return ENOTSUP;
		if (c.bytes != sizeof(struct mi8_raw_rwframe) + MI8_RAW_FRAME ||
		    (size_t)uio_resid(uio) != c.bytes || c.a != MI8_RAW_W || c.b != MI8_RAW_H ||
		    c.c != MI8_RAW_STRIDE || c.d != 1) return EINVAL;
		lck_mtx_lock(&mi8_raw_keep_lock);
		loader_recording[0] = 0;
		loader_recording[1] = 0;
		loader_recording[2] = 0;
		error = uiomove((caddr_t)mi8_raw_keep, (int)c.bytes, uio);
		const struct mi8_raw_rwframe *header = (const void *)mi8_raw_keep;
		if (!error && (memcmp(header->magic, "RWFRAME1", 8) || header->header_bytes != sizeof(*header) ||
		    header->width != MI8_RAW_W || header->height != MI8_RAW_H || header->stride != MI8_RAW_STRIDE ||
		    header->format != 1 || header->sensor != mi8_raw_profile->sensor)) error = EINVAL;
		if (!error) {
			uint32_t fnv = 2166136261u;
			const uint8_t *raw = (const uint8_t *)(header + 1);
			for (unsigned i = 0; i < MI8_RAW_FRAME; i++) fnv = (fnv ^ raw[i]) * 16777619u;
			mi8_tpg_cache_sync((const void *)mi8_raw_keep, c.bytes);
			loader_recording[0] = kvtophys(mi8_raw_keep);
			loader_recording[1] = c.bytes;
			loader_recording[2] = (uint64_t)mi8_raw_keep;
			say("mi8cam: RAW RAM keep seq=%llu focus=%u bytes=%u fnv=%#x\n", header->sequence, header->focus, c.bytes, fnv);
		}
		lck_mtx_unlock(&mi8_raw_keep_lock);
		return error;
	}
	/* Queue controls for the capture thread. A different physical sensor
	 * requires a fresh session so pins, clocks and DMA are released first. */
	if (c.bytes || uio_resid(uio)) return EINVAL;
	if (c.command == 3 && c.a >= 1 && c.a <= 3) {
		if (mi8_raw_profiles[c.a - 1].sequence_count < 4) return ENOENT;
		lck_mtx_lock(&mi8_raw_frame_lock);
		if (mi8_raw_sensor_selected && c.a != mi8_raw_dev_header_sensor) {
			lck_mtx_unlock(&mi8_raw_frame_lock);
			return EBUSY;
		}
		mi8_raw_requested_sensor = c.a;
		lck_mtx_unlock(&mi8_raw_frame_lock);
		wakeup(&mi8_raw_requested_sensor);
	} else if (c.command == 1 && c.a <= 0xffffu && c.b <= 0xffffu && c.c <= 0xffffu) {
		uint64_t exposure = (1ull << 63) | ((uint64_t)c.c << 32) | ((uint64_t)c.b << 16) | c.a;
		__atomic_store_n(&mi8_raw_pending_exposure, exposure, __ATOMIC_RELEASE);
	} else if (c.command == 4 && c.a <= 1023 && mi8_raw_profile->vaf) {
		__atomic_store_n(&mi8_raw_pending_focus, c.a, __ATOMIC_RELEASE);
	} else {
		return EINVAL;
	}
	return 0;
}

static const struct cdevsw mi8_raw_dev_cdevsw = {
	.d_open = mi8_raw_dev_open, .d_close = mi8_raw_dev_close, .d_read = mi8_raw_dev_read,
	.d_write = mi8_raw_dev_write, .d_ioctl = eno_ioctl, .d_stop = eno_stop,
	.d_reset = eno_reset, .d_select = eno_select, .d_mmap = eno_mmap,
	.d_strategy = eno_strat, .d_type = 0
};

static int mi8_raw_dev_made;

static int
mi8_raw_dev_make(void)
{
	int major;
	if (mi8_raw_dev_made) return 0;
	major = cdevsw_add(-1, &mi8_raw_dev_cdevsw);
	if (major < 0 || devfs_make_node(makedev(major, 0), DEVFS_CHAR, UID_ROOT, GID_WHEEL,
	    0666, "redwood-camera") == NULL) {
		say("mi8cam: camdev %s\n", major < 0 ? "cdevsw_add failed" : "devfs_make_node failed");
		return ENXIO;
	}
	mi8_raw_dev_made = 1;
	uint32_t keep = 0;
	(void)PE_parse_boot_argn("mi8_camera_keep_raw", &keep, sizeof(keep));
	if (keep && kmem_alloc_contig(kernel_map, &mi8_raw_keep,
	    round_page(sizeof(struct mi8_raw_rwframe) + 4032u * 3024u * 5u / 4u), PAGE_MASK, 0, 0,
	    KMA_KOBJECT | KMA_ZERO | KMA_DATA, VM_KERN_MEMORY_IOKIT) != KERN_SUCCESS) {
		mi8_raw_keep = 0;
		say("mi8cam: RAW RAM keep allocation failed\n");
	}
	say("mi8cam: camdev /dev/redwood-camera made (stage 7, one reader)\n");
	return 0;
}

#endif /* MI8_CAMERA_RAW_INCLUDED */
