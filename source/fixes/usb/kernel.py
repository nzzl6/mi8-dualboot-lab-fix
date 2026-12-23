"""Install the local Alioth device stack in a temporary dipper build."""
from pathlib import Path
import sys

root, ref = map(Path, sys.argv[1:])
dev = root / 'bsd/dev'
base = ref / 'xnu/files/bsd/dev'

def insert(path, anchor, addition):
    path = root / path
    s = path.read_text()
    if s.count(anchor) != 1:
        raise ValueError(anchor)
    path.write_text(s.replace(anchor, anchor + addition))

def create(path, text):
    with path.open('x') as out:
        out.write(text)

for ext in ('h', 'regs.h'):
    name = 'hakios.dwc3' + ('.h' if ext == 'h' else ext)
    create(dev / name, (base / name).read_text())
create(dev / 'mi8_dwc3.c', (base / 'hakios.dwc3.c').read_text())
create(root / 'iokit/Kernel/Mi8USBMux.cpp',
       (ref / 'xnu/files/iokit/Kernel/hakios.usbmux.cpp').read_text())
insert('iokit/conf/files', 'iokit/Kernel/MiniIOMobileFramebuffer.cpp\t\toptional iokitcpp',
       '\niokit/Kernel/Mi8USBMux.cpp\toptional iokitcpp')
insert('bsd/conf/files', 'bsd/dev/mi8_rproc.c\tstandard',
       '\nbsd/dev/mi8_dwc3.c\tstandard\nbsd/dev/mi8_usb.c\tstandard')
insert('bsd/dev/mi8_rproc.c', 'void\nmi8_rproc_init(void)\n{',
       '\n\textern void hakios_usb_init(void);\n\thakios_usb_init();')
ret = 'osfmk/arm64/loader_return.c'
insert(ret, 'static void loader_log_put_locked(char c);', '''
char loader_log_tee[4 * 1024 * 1024];
volatile uint64_t loader_log_tee_total;
extern void hakios_usb_quiesce(void);
''')
insert(ret, '\nloader_log_put_locked(char c)\n{', '''
    uint64_t pos = loader_log_tee_total;
    loader_log_tee[pos % sizeof(loader_log_tee)] = c;
    __atomic_store_n(&loader_log_tee_total, pos + 1, __ATOMIC_RELEASE);
''')
insert(ret, '\tpsci_smp_stop_others();\n#endif', '\n\thakios_usb_quiesce();')

s = (base / 'hakios.usb.c').read_text()
def cut(a, b, replacement=''):
    global s
    i = s.index(a)
    s = s[:i] + replacement + s[s.index(b, i):]

cut('/*', '#include <stdarg.h>')
cut('/*\n * (12-03)', '#define GCC_BASE', '#include <kern/kalloc.h>\n#include <sys/sysctl.h>\n')
cut('static void\nlook_power', 'static bool\ndwc_readable')
cut('static void\nlook_controller', '#define USB_VID', r'''
/* SDM845 apps-smmu, ssusb@a600000. Never change another driver's mapping. */
static bool
mi8_usb_bypass(void)
{
    uint32_t control = rd(smmu, 0), id = rd(smmu, 0x20);
    unsigned count = id & 255, hits = 0;
    say("mi8usb: sCR0=%#x IDR0=%#x IDR1=%#x\n", control, id, rd(smmu, 0x24));
    if (!(id & (1u << 27)) || !count || count > 128 || (control & (1u << 3)))
        return false;
    for (unsigned i = 0; i < count; ++i) {
        uint32_t smr = rd(smmu, 0x800 + 4*i);
        if (!(smr >> 31) || ((smr ^ USB_SID) & 0x7fff & ~(smr >> 16)))
            continue;
        say("mi8usb: SID 740 SMR%u=%#x S2CR=%#x\n", i, smr, rd(smmu, 0xc00 + 4*i));
        if (++hits > 1 || ((rd(smmu, 0xc00 + 4*i) >> 16) & 3) != 1)
            return false;
    }
    return hits == 1 || !(control & (1u << 10));
}

''')
s = s.replace('#include <sys/hakios.board.h>', '').replace('extern lck_mtx_t hakios_smmu_lock;', '')
s = s.replace('USB_SID                 0x0u', 'USB_SID                 0x740u')
s = s.replace('rd(gcc, 0xf018)', 'rd(gcc, 0xf00c)')
s = s.replace('extern int hakios_otg_vbus(void);', 'static int hakios_otg_vbus(void) { return -1; }')
cut('#define USB_VID', '#define POLL_US')
cut('static char usb_name[', '\n')
cut('\t{\n\t\tchar name[sizeof(usb_name)]', '\tif (!dwc_readable()')
cut('\tstruct dwc3_identity identity = {', '\tint r = dwc3_init', '''
    if (level != 3 || !mux_asked || !mux_serial[0])
        return -1;
    struct dwc3_identity identity = {
        .vid = 0x05ac, .pid = 0x12a8, .manufacturer = "Apple Inc.",
        .product = "iPhone", .serial = mux_serial, .mux = 1, .bcd_device = 0x1006
    };
''')
cut('} else {\n\t\tsay("usb: THE CONTROLLER IS THE KERNEL\'S: a serial port', '\n\tlog_at =', '}')
s = s.replace('serial %s', 'system UDID').replace('mux_serial, usb_dma_pa);', 'usb_dma_pa);')
dma = Path(__file__).with_name('dma.inc').read_text()
s = s.replace('static unsigned setups_said;', dma + '\nstatic unsigned setups_said;')
s = s.replace('static uint32_t level;', 'static bool mi8_direct;\nstatic uint32_t level;')
cut('\tusb_dma_pa = kvtophys', '\tmajor = cdevsw_add', '''
    if (!mi8_direct) {
        if (!usb_map_pages()) {
            say("mi8usb: no safe DMA mapping\\n");
            return;
        }
    } else {
        usb_dma_pa = kvtophys((vm_offset_t)usb_dma);
        if (!usb_dma_pa)
            return;
        for (vm_offset_t off = PAGE_SIZE; off < sizeof(usb_dma); off += PAGE_SIZE)
            if (kvtophys((vm_offset_t)usb_dma + off) != usb_dma_pa + off)
                return;
    }
    mi8_usb_stage = 6;
''')
s = s.replace('if (!usb_owned) {\n\t\treturn;\n\t}\n\tusb_stopping = true;',
              '''if (!usb_owned) {
        if (usb_changed && (rd(dwc, DWC3_DSTS) & (1u << 22)))
            usb_restore_mapping();
        return;
    }
    usb_stopping = true;''')
s = s.replace('r = dwc3_stop(usb_dev);\n\tusb_owned = false;',
              'r = dwc3_stop(usb_dev);\n\tif (!r) usb_restore_mapping();\n\tusb_owned = false;')
assert s.count('if (!r) usb_restore_mapping();') == 1
s = s.replace('static uint32_t level;', '''
static uint32_t level;
static int mi8_usb_stage;
SYSCTL_INT(_kern, OID_AUTO, mi8_usb_stage, CTLFLAG_RD | CTLFLAG_LOCKED,
           &mi8_usb_stage, 0, "Dipper USB initialization stage");
''')
s = s.replace('r = dwc3_start(usb_dev);', '''r = dwc3_start(usb_dev);
        mi8_usb_stage = r == 0 ? 7 : -7;''')
s = s.replace('case DWC3_TRACE_DEVICE_EVENT:', '''case DWC3_TRACE_DEVICE_EVENT:
        mi8_usb_stage = 100 + (a & 15);''')
s = s[:s.index('void hakios_usb_init(void);')] + r'''
void hakios_usb_init(void);
void
hakios_usb_init(void)
{
    uint32_t released = 0, probe = 0;
    PE_parse_boot_argn("mi8usb_probe", &probe, sizeof(probe));
    PE_parse_boot_argn("usb", &level, sizeof(level));
    if (!probe && level != 3)
        return;
    mi8_usb_stage = 1;
    if (!probe && (!PE_parse_boot_argn("usbfree", &released, sizeof(released)) || released != 1))
        return;
    mi8_usb_stage = 2;
    gcc = ml_io_map(GCC_BASE, 0x10000);
    smmu = ml_io_map(SMMU_BASE, 0x80000);
    if (!gcc || !smmu)
        return;
    mi8_usb_stage = 3;
    say("mi8usb: power=%#x reset=%#x master=%#x sleep=%#x utmi=%#x\n",
        rd(gcc, 0xf004), rd(gcc, 0xf000), rd(gcc, 0xf00c), rd(gcc, 0xf010), rd(gcc, 0xf014));
    if (!dwc_readable() || (rd(gcc, GCC_USB30_PRIM_BCR) & 1))
        return;
    mi8_usb_stage = 4;
    bool bypass = mi8_usb_bypass();
    dwc = ml_io_map(DWC3_BASE, 0x100000);
    if (!dwc)
        return;
    say("mi8usb: probe=%u bypass=%u core=%#x gctl=%#x dctl=%#x dsts=%#x hs=%#x\n",
        probe, bypass, rd(dwc, DWC3_GSNPSID), rd(dwc, DWC3_GCTL), rd(dwc, DWC3_DCTL),
        rd(dwc, DWC3_DSTS), rd(dwc, QSCRATCH_HS_PHY_CTRL));
    say("mi8usb: CB41 free=%u\n", usb_bank_free());
    if (probe)
        return;
    mi8_direct = bypass;
    mi8_usb_stage = 5;
    take_controller();
}
'''
# The reference userspace daemon owns the USB character device.  Its TCP
# connections to loopback lockdownd must look like a kernel USB mux
# (AppleUSBDeviceMux's TCP_PEER_PID 0).  Patch only that peer lookup; see
# the same adaptation in hakios-alioth's xnu-device.patch.
tcp = root / 'bsd/netinet/tcp_usrreq.c'
t = tcp.read_text()
lookup = 'static int\ntcp_lookup_peer_pid_locked(struct socket *so, pid_t *out_pid)\n'
if t.count(lookup) != 1:
    raise ValueError("tcp_lookup_peer_pid_locked anchor")
t = t.replace(lookup, 'extern int hakios_usb_mux_pid(void);\n\n' + lookup)
peer = '\t\t*out_pid = finp->inp_socket->last_pid;\n'
if t.count(peer) != 1:
    raise ValueError("tcp peer pid assignment anchor")
t = t.replace(peer, peer + '''\t\t/* This phone's usbmux daemon is its AppleUSBDeviceMux.  Lockdownd
\t\t * accepts a loopback peer as USB only when its peer is the kernel. */
\t\tif (*out_pid > 0 && *out_pid == hakios_usb_mux_pid())
\t\t\t*out_pid = 0;
''')
tcp.write_text(t)
assert s.count('if (udid') == 0 and s.count('mux_pid = proc_selfpid();') >= 2
assert s.count('case HAKIOS_USB_HOST: {') == 1 and s.count('HAKIOS_USB_HOST') >= 2
assert 'return EPERM;' not in s
assert '0x740u' in s and '0xf00c' in s and 'hakios-alioth' not in s
create(dev / 'mi8_usb.c', s)
