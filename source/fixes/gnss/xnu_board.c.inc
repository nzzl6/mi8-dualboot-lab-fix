/* Experimental live GNSS device provider. Explicit mi8_gnss_stage=3 only. */
#include <kern/sched_prim.h>
#include <sys/conf.h>
#include <sys/fcntl.h>
#include <sys/filio.h>
#include <sys/select.h>
#include <sys/uio.h>
#include <miscfs/devfs/devfs.h>
#include "mi8_gnss_bcm_link.h"

extern bool redwood_spmi_maps(vm_offset_t *, vm_offset_t *, vm_offset_t *);
static LCK_GRP_DECLARE(gnss_group, "mi8-gnss");
static LCK_MTX_DECLARE(gnss_lock, &gnss_group);

enum { GNSS_RAW = 0, GNSS_CONTROL, GNSS_STANDBY };
enum { GNSS_HOST = 4, GNSS_RESPONSE, GNSS_RESET, GNSS_REQUEST };
static const struct { uint32_t physical; uint32_t config; } gnss_pins[] = {
    {0x03d59000, (2u << 2) | (2u << 6)}, /* gpio89, qup4 */
    {0x03d5a000, (3u << 2) | (2u << 6)}, /* gpio90, qup4 */
    {0x03d5b000, (3u << 2) | (2u << 6)}, /* gpio91, qup4 */
    {0x03d5c000, (3u << 2) | (2u << 6)}, /* gpio92, qup4 */
    {0x03981000, 0}, /* gpio129, HOST_REQ */
    {0x03984000, 0}, /* gpio132, MCU_RESP */
    {0x03985000, 1u << 9}, /* gpio133, NSTANDBY */
    {0x0398f000, 1u << 9}, /* gpio143, MCU_REQ */
};
struct gnss_pmic_pin {
    vm_offset_t read_base, write_base;
    uint8_t saved[7];
    unsigned subtype;
    bool touched;
};
struct gnss_saved_pin { vm_offset_t page, reg; uint32_t config, output; };
static struct {
    struct mi8_geni_spi spi;
    struct bcm_link link;
    struct gnss_saved_pin pin[8];
    vm_offset_t se, gcc;
    uint32_t vote, clock_config;
    struct gnss_pmic_pin clk_pin, power_pin;
    bool clock_started, powered, standby, raw_open;
    bool reset_request, ready;
    uint64_t power_time;
    uint64_t bytes_rx, bytes_tx;
    unsigned transfers, read_checks, select_checks, receive_checks;
    struct selinfo raw_sel, control_sel;
} gnss;

/* PM8998 SID0 GPIO16/19 resolve to peripherals 0xcf/0xd2. Never select by subtype
 * alone: the SPMI peripheral address and APPS ownership must both match. */
static bool gnss_pmic_access(struct gnss_pmic_pin *pin, bool write, unsigned reg, uint8_t *value)
{
    vm_offset_t base = write ? pin->write_base : pin->read_base;
    if (!base) return false;
    redwood_spmi_lock();
    if (write) wr(base + 0x10, *value);
    wr(base, (write ? 0 : 1u << 27) | (reg << 4));
    bool result = false;
    for (unsigned i = 0; i < 2000; ++i) {
        uint32_t status = rd(base + 8);
        if (status & 1u) {
            result = !(status & 0xeu);
            if (result && !write) *value = (uint8_t)rd(base + 0x18);
            break;
        }
        delay(1);
    }
    redwood_spmi_unlock();
    return result;
}

static bool gnss_pmic_set(struct gnss_pmic_pin *pin, unsigned reg, uint8_t value)
{
    uint8_t actual = 0;
    if (!gnss_pmic_access(pin, false, reg, &actual)) return false;
    if (actual == value) return true;
    return gnss_pmic_access(pin, true, reg, &value) &&
           gnss_pmic_access(pin, false, reg, &actual) && actual == value;
}

static bool gnss_power_prepare(struct gnss_pmic_pin *pin, unsigned gpio)
{
    vm_offset_t core, config, observer;
    if (!redwood_spmi_maps(&core, &config, &observer)) return false;
    unsigned channels = rd(core + 4) & 0x7ffu;
    if (!channels || channels > 512 || rd(core) < 0x50000000u || rd(core) >= 0x70000000u) return false;
    unsigned channel;
    for (channel = 0; channel < channels; ++channel) {
        if (((rd(core + 0x900 + channel * 4) >> 8) & 0xfff) == 0xbf + gpio &&
            !(rd(config + 0x700 + channel * 4) & 7u)) break;
    }
    if (channel == channels) return false;
    pin->read_base = observer + 0x80UL * channel;
    pin->write_base = ml_io_map_unmappable(0x0c600000UL + 0x10000UL * channel,
                                          PAGE_SIZE, VM_WIMG_IO);
    uint8_t type = 0, subtype = 0;
    if (!pin->write_base || !gnss_pmic_access(pin, false, 4, &type) ||
        !gnss_pmic_access(pin, false, 5, &subtype) || type != 0x10) return false;
    if (subtype != 0x11 && subtype != 0x10 && subtype != 1 && subtype != 5 && subtype != 9 && subtype != 0xd) return false;
    pin->subtype = subtype;
    if (!gnss_pmic_access(pin, false, 0x40, &pin->saved[0]) ||
        !gnss_pmic_access(pin, false, 0x41, &pin->saved[1]) ||
        !gnss_pmic_access(pin, false, 0x46, &pin->saved[6]) ||
        !gnss_pmic_access(pin, false, 0x42, &pin->saved[2]) ||
        (subtype >= 0x10 && !gnss_pmic_access(pin, false, 0x44, &pin->saved[4]))) return false;
    pin->touched = true;
    say("mi8gnss-live: PM8998 GPIO%u channel=%u subtype=%#x mode=%#x vin=%#x enable=%#x\n",
        gpio, channel, subtype, pin->saved[0], pin->saved[1], pin->saved[6]);
    return true;
}

static bool gnss_power_on(void)
{
    struct gnss_pmic_pin *clk = &gnss.clk_pin, *power = &gnss.power_pin;
    if (!gnss_power_prepare(clk, 16) || !gnss_power_prepare(power, 19)) return false;
    /* dipper gps_clk_default: func1, VIN0, no pull, output-low. */
    if (!gnss_pmic_set(clk, 0x41, 0) || !gnss_pmic_set(clk, 0x42, 5)) return false;
    if (clk->subtype >= 0x10) {
        if (!gnss_pmic_set(clk, 0x44, 2) || !gnss_pmic_set(clk, 0x40, 1)) return false;
    } else if (!gnss_pmic_set(clk, 0x40, 0x14)) return false;
    if (!gnss_pmic_set(clk, 0x46, clk->saved[6] | 0x80) ||
        !gnss_pmic_set(power, 0x41, 1)) return false;
    if (power->subtype >= 0x10) {
        if (!gnss_pmic_set(power, 0x44, 0x80) || !gnss_pmic_set(power, 0x40, 1)) return false;
    } else if (!gnss_pmic_set(power, 0x40, 0x11)) return false;
    return gnss_pmic_set(power, 0x46, power->saved[6] | 0x80);
}

static void gnss_pmic_restore(struct gnss_pmic_pin *pin, unsigned gpio)
{
    if (pin->touched) {
        bool ok = gnss_pmic_set(pin, 0x46, pin->saved[6] & ~0x80u);
        for (unsigned i = 0; i <= 4; i++) {
            if (i == 3 || (i == 4 && pin->subtype < 0x10)) continue;
            ok = gnss_pmic_set(pin, 0x40 + i, pin->saved[i]) && ok;
        }
        ok = gnss_pmic_set(pin, 0x46, pin->saved[6]) && ok;
        say("mi8gnss-live: GPIO%u restore=%u\n", gpio, ok ? 1 : 0);
    }
    if (pin->write_base) ml_io_unmap(pin->write_base, PAGE_SIZE);
    *pin = (struct gnss_pmic_pin){0};
}

static void gnss_sleep_ms(__unused void *ctx, unsigned ms)
{
    assert_wait_timeout((event_t)&gnss, THREAD_UNINT, ms, NSEC_PER_MSEC);
    thread_block(THREAD_CONTINUE_NULL);
}

static void gnss_gpio_set(unsigned pin, bool value)
{
    wr(gnss.pin[pin].reg + 4, value ? 2 : 0);
    settle();
}
static int gnss_mcu_request(__unused void *ctx, int value) { gnss_gpio_set(GNSS_REQUEST, value != 0); return 0; }
static int gnss_mcu_response(__unused void *ctx) { return rd(gnss.pin[GNSS_RESPONSE].reg + 4) & 1u; }
static int gnss_host_request(__unused void *ctx) { return rd(gnss.pin[GNSS_HOST].reg + 4) & 1u; }
static int gnss_spi_exchange(__unused void *ctx, const uint8_t *tx, uint8_t *rx, size_t n)
{
    return mi8_geni_spi_transfer(&gnss.spi, tx, rx, n);
}

/* Save and restore only the dedicated resources that this test acquires. */
static void gnss_board_finish(void)
{
    if (gnss.pin[GNSS_RESET].page) gnss_gpio_set(GNSS_RESET, false);
    if (gnss.pin[GNSS_REQUEST].page) gnss_gpio_set(GNSS_REQUEST, false);
    for (unsigned i = 0; i < 8; ++i) {
        struct gnss_saved_pin *p = &gnss.pin[i];
        if (!p->page) continue;
        wr(p->reg + 4, p->output);
        wr(p->reg, p->config);
        ml_io_unmap(p->page, PAGE_SIZE);
        p->page = 0;
    }
    gnss_pmic_restore(&gnss.power_pin, 19);
    gnss_pmic_restore(&gnss.clk_pin, 16);
    if (gnss.se) ml_io_unmap(gnss.se, MI8_GNSS_SE_SIZE);
    gnss.se = 0;
    if (gnss.clock_started) {
        uint32_t current = rd(gnss.gcc + MI8_GNSS_GCC_VOTE);
        wr(gnss.gcc + MI8_GNSS_GCC_VOTE, current & ~(MI8_GNSS_GCC_VOTES & ~gnss.vote));
        (void)mi8_gnss_clock_update(gnss.gcc + MI8_GNSS_GCC_RCG, gnss.clock_config);
    }
    gnss.clock_started = gnss.powered = gnss.standby = gnss.ready = false;
    gnss.link.faulted = 1;
}

static bool gnss_board_begin(void)
{
    if (gnss.powered) return true;
    gnss.gcc = gcc();
    if (!gnss.gcc) return false;
    gnss.vote = rd(gnss.gcc + MI8_GNSS_GCC_VOTE);
    if (gnss.vote & MI8_GNSS_SE_VOTE) return false;
    vm_offset_t rcg = gnss.gcc + MI8_GNSS_GCC_RCG;
    gnss.clock_config = rd(rcg + 4);
    gnss.clock_started = true;
    if (!mi8_gnss_clock_update(rcg, (gnss.clock_config & ~0x371fu) | 3u)) goto fail;
    wr(gnss.gcc + MI8_GNSS_GCC_VOTE, gnss.vote | MI8_GNSS_GCC_VOTES);
    for (unsigned i = 0; i < 1000; ++i) {
        if (!((rd(gnss.gcc + MI8_GNSS_S4_CBCR) | rd(gnss.gcc + MI8_GNSS_M_AHB_CBCR) |
               rd(gnss.gcc + MI8_GNSS_S_AHB_CBCR)) & (1u << 31))) break;
        delay(10);
    }
    if ((rd(gnss.gcc + MI8_GNSS_S4_CBCR) | rd(gnss.gcc + MI8_GNSS_M_AHB_CBCR) |
         rd(gnss.gcc + MI8_GNSS_S_AHB_CBCR)) & (1u << 31)) goto fail;
    gnss.se = ml_io_map_unmappable(MI8_GNSS_SE_PHYS, MI8_GNSS_SE_SIZE, VM_WIMG_IO);
    if (!gnss.se) goto fail;
    gnss.spi = (struct mi8_geni_spi){ .context = (void *)gnss.se,
        .read = mi8_gnss_mmio_read, .write = mi8_gnss_mmio_write,
        .now_us = mi8_gnss_time, .delay_us = mi8_gnss_delay };
    if (mi8_geni_spi_init(&gnss.spi)) goto fail;
    for (unsigned i = 0; i < 8; ++i) {
        vm_offset_t phys = gnss_pins[i].physical, base = phys & ~(vm_offset_t)(PAGE_SIZE - 1);
        struct gnss_saved_pin *p = &gnss.pin[i];
        p->page = ml_io_map_unmappable(base, PAGE_SIZE, VM_WIMG_IO);
        if (!p->page) goto fail;
        p->reg = p->page + phys - base;
        p->config = rd(p->reg);
        p->output = rd(p->reg + 4) & 2u;
        if (i >= GNSS_RESET) gnss_gpio_set(i, false);
        wr(p->reg, gnss_pins[i].config);
    }
    if (!gnss_power_on()) goto fail;
    gnss_sleep_ms(NULL, 20);
    gnss.link.transfer = gnss_spi_exchange;
    gnss.link.set_request = gnss_mcu_request;
    gnss.link.response = gnss_mcu_response;
    gnss.link.host_request = gnss_host_request;
    gnss.link.delay_ms = gnss_sleep_ms;
    if (bcm_link_reset(&gnss.link) != BCM_OK) goto fail;
    gnss.powered = true;
    gnss.power_time = now_us();
    say("mi8gnss-live: SPI and power initialized\n");
    return true;
fail:
    gnss_board_finish();
    return false;
}

static int gnss_open(dev_t dev, __unused int flags, __unused int format, __unused struct proc *p)
{
    if (minor(dev) != GNSS_RAW) return 0;
    lck_mtx_lock(&gnss_lock);
    int error = 0;
    if (gnss.raw_open) error = EBUSY;
    else if (!gnss.powered || !gnss.standby) error = ENXIO;
    else { gnss.raw_open = true; say("mi8gnss-live: ttyBCM opened\n"); }
    lck_mtx_unlock(&gnss_lock);
    return error;
}

static int gnss_close(dev_t dev, __unused int flags, __unused int format, __unused struct proc *p)
{
    if (minor(dev) == GNSS_RAW) {
        lck_mtx_lock(&gnss_lock);
        gnss.raw_open = false;
        say("mi8gnss-live: ttyBCM closed tx=%llu rx=%llu\n", gnss.bytes_tx, gnss.bytes_rx);
        gnss_board_finish();
        selwakeup(&gnss.raw_sel);
        selwakeup(&gnss.control_sel);
        lck_mtx_unlock(&gnss_lock);
    }
    return 0;
}

static int gnss_read(dev_t dev, struct uio *uio, __unused int flags)
{
    uint8_t data[1024]; size_t size = 0;
    int error = 0;
    lck_mtx_lock(&gnss_lock);
    size_t capacity = MIN(sizeof(data), (size_t)uio_resid(uio));
    if (minor(dev) == GNSS_STANDBY) {
        if (uio_offset(uio) == 0 && capacity >= 2) {
            data[0] = gnss.standby ? '1' : '0'; data[1] = '\n'; size = 2;
        }
    } else if (minor(dev) == GNSS_CONTROL) {
        static const char message[] = "BBD:RESET_REQ";
        if (gnss.reset_request && capacity >= sizeof(message)) {
            memcpy(data, message, sizeof(message)); size = sizeof(message);
            gnss.reset_request = false;
        }
    } else if (!gnss.raw_open || !gnss.powered || !gnss.standby) error = ENXIO;
    else if (capacity && bcm_link_drain(&gnss.link, data, capacity, &size) != BCM_OK) {
        gnss.reset_request = true; error = EIO; selwakeup(&gnss.control_sel);
    }
    if (minor(dev) == GNSS_RAW) {
        gnss.bytes_rx += size;
        if (gnss.read_checks++ < 12)
            say("mi8gnss-live: raw read size=%zu error=%d host_req=%u\n", size, error,
                gnss.powered ? gnss_host_request(NULL) : 0);
    }
    if (!error && size) error = uiomove((caddr_t)data, (int)size, uio);
    lck_mtx_unlock(&gnss_lock);
    return error;
}

static int gnss_write(dev_t dev, struct uio *uio, __unused int flags)
{
    uint8_t data[1024]; int error = 0;
    lck_mtx_lock(&gnss_lock);
    while (uio_resid(uio) > 0) {
        user_ssize_t before = uio_resid(uio);
        size_t length = MIN(sizeof(data) - 1, (size_t)before);
        if (minor(dev) != GNSS_RAW && (size_t)before > length) { error = EINVAL; break; }
        error = uiomove((caddr_t)data, (int)length, uio);
        if (error) break;
        data[length] = 0;
        if (minor(dev) == GNSS_STANDBY) {
            if (data[0] != '0' && data[0] != '1') error = EINVAL;
            else if (!gnss.powered && data[0] == '0') continue;
            else if (!gnss_board_begin()) error = EIO;
            else {
                gnss.standby = data[0] == '1';
                gnss_gpio_set(GNSS_RESET, gnss.standby);
                gnss.ready = false;
                gnss.reset_request = false;
                if (bcm_link_reset(&gnss.link) != BCM_OK) error = EIO;
                say("mi8gnss-live: nstandby=%u\n", gnss.standby ? 1 : 0);
            }
            if (error) uio_setresid(uio, before);
        } else if (minor(dev) == GNSS_CONTROL) {
            if (!strncmp((char *)data, "ESW:READY", 9)) gnss.ready = true;
            if (!strncmp((char *)data, "ESW:NOTREADY", 12) || !strncmp((char *)data, "ESW:CRASHED", 11)) gnss.ready = false;
            say("mi8gnss-live: BBD control ready=%u\n", gnss.ready ? 1 : 0);
        } else {
            size_t sent = 0;
            enum bcm_result result = gnss.raw_open && gnss.powered && gnss.standby ?
                bcm_link_write(&gnss.link, data, length, &sent) : BCM_INVALID;
            if (result != BCM_OK) {
                say("mi8gnss-live: write failed link=%d\n", result);
                uio_setresid(uio, before - (user_ssize_t)sent);
                gnss.reset_request = true;
                selwakeup(&gnss.control_sel);
                error = EIO;
            }
            gnss.bytes_tx += sent;
            if (++gnss.transfers <= 8 || error || gnss.transfers % 100 == 0)
                say("mi8gnss-live: SSI transfer=%u ack=%zu result=%d tx=%llu rx=%llu\n",
                    gnss.transfers, sent, error, gnss.bytes_tx, gnss.bytes_rx);
        }
        if (error) break;
    }
    lck_mtx_unlock(&gnss_lock);
    return error;
}

static int gnss_select(dev_t dev, int which, void *wql, struct proc *p)
{
    lck_mtx_lock(&gnss_lock);
    int ready = 0;
    if (which == FWRITE || minor(dev) == GNSS_STANDBY) ready = 1;
    else if (which == FREAD && minor(dev) == GNSS_CONTROL) {
        ready = gnss.reset_request;
        if (!ready) selrecord(p, &gnss.control_sel, wql);
    } else if (which == FREAD && minor(dev) == GNSS_RAW) {
        ready = gnss.powered && gnss.standby && (gnss.link.count != 0);
        if (gnss.select_checks++ < 12)
            say("mi8gnss-live: raw select ready=%d queued=%zu\n", ready, (size_t)gnss.link.count);
        if (!ready) selrecord(p, &gnss.raw_sel, wql);
    }
    lck_mtx_unlock(&gnss_lock);
    return ready;
}

static int gnss_ioctl(dev_t dev, u_long cmd, caddr_t data, __unused int f, __unused struct proc *p)
{
    if (cmd != FIONREAD) return ENOTTY;
    lck_mtx_lock(&gnss_lock);
    *(int *)data = minor(dev) == GNSS_RAW ? (int)gnss.link.count : 0;
    lck_mtx_unlock(&gnss_lock);
    return 0;
}

static const struct cdevsw gnss_devices = {
    .d_open = gnss_open, .d_close = gnss_close, .d_read = gnss_read, .d_write = gnss_write,
    .d_ioctl = gnss_ioctl, .d_stop = eno_stop, .d_reset = eno_reset, .d_select = gnss_select,
    .d_mmap = eno_mmap, .d_strategy = eno_strat, .d_type = 0
};

static void gnss_poll_thread(__unused void *ctx, __unused wait_result_t result)
{
    for (;;) {
        lck_mtx_lock(&gnss_lock);
        if (gnss.powered && !gnss.raw_open && now_us() - gnss.power_time > 5000000) gnss_board_finish();
        if (gnss.powered && gnss.standby && gnss.raw_open && !gnss.link.faulted &&
            !gnss.link.count && gnss_host_request(NULL)) {
            enum bcm_result status = bcm_link_receive(&gnss.link);
            if (gnss.receive_checks++ < 16 || status != BCM_OK)
                say("mi8gnss-live: HOST_REQ receive result=%d queued=%zu\n",
                    status, (size_t)gnss.link.count);
            if (status != BCM_OK) gnss.reset_request = true;
        }
        if (gnss.link.count) selwakeup(&gnss.raw_sel);
        if (gnss.reset_request) selwakeup(&gnss.control_sel);
        unsigned interval = gnss.powered ? 20 : 250;
        lck_mtx_unlock(&gnss_lock);
        gnss_sleep_ms(NULL, interval);
    }
}

static void mi8_gnss_register_live(void)
{
    int major = cdevsw_add(-1, &gnss_devices);
    if (major < 0) return;
    if (!devfs_make_node(makedev(major, GNSS_RAW), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0600, "mi8-gnss-raw") ||
        !devfs_make_node(makedev(major, GNSS_CONTROL), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0600, "mi8-gnss-control") ||
        !devfs_make_node(makedev(major, GNSS_STANDBY), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0600, "mi8-gnss-standby")) return;
    thread_t worker;
    if (kernel_thread_start(gnss_poll_thread, NULL, &worker) == KERN_SUCCESS) thread_deallocate(worker);
    say("mi8gnss-live: character device interfaces registered\n");
}

