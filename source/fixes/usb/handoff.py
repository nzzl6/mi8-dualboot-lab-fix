"""Apply after reconnect.py, to an EFI build copy only."""
from pathlib import Path
import sys

def prepare(src):
    def replace(old, new):
        nonlocal src
        if src.count(old) != 1:
            raise ValueError(old)
        src = src.replace(old, new)
    replace('static usb_device_protocol *USB;', '')
    replace('static void usb_poll_command(void);', '''
static usb_device_protocol *USB;
static int usb_lent;
static void usb_poll_command(void);''')
    replace('/* --- device tree ---------------------------------------------------- */', r'''
    /* The payload may request a mode, but only this loader can grant ownership. */
    int mode = -1;
    for (const char *c = ba->commandLine; *c; ++c) {
        if (c != ba->commandLine && c[-1] != ' ') continue;
        if (starts_with(c, "usbfree=")) return 0;
        if (!starts_with(c, "usb=")) continue;
        if (mode != -1 || !c[4] || (c[5] && c[5] != ' ')) return 0;
        mode = c[4] - '0';
        if (mode != 0 && mode != 3) return 0;
    }
    if (mode == 3 && checkpoint != CHECKPOINT_SELFTEST) {
        const char grant[] = " usbfree=1";
        if (!USB || !USB->stop || n + sizeof(grant) > BOOT_LINE_LENGTH ||
            EFI_ERROR(USB->stop())) {
            print("mi8usb: ownership denied\n");
            return 0;
        }
        usb_lent = 1;
        memcpy(ba->commandLine + n, grant, sizeof(grant));
    }
    /* --- device tree ---------------------------------------------------- */''')
    replace('if (USB == NULL) {', 'if (usb_lent || USB == NULL) {')
    replace('if (!run_kernel(have_cp, cp)) {', '''int ran = run_kernel(have_cp, cp);
            if (usb_lent) {
                /* Even a hung XNU may still own DMA. Reset before using EFI again. */
                ST->rt->reset_system(0, 0, 0, NULL);
                for (;;) {}
            }
            if (!ran) {''')
    return src

if __name__ == '__main__':
    path = Path(sys.argv[1])
    path.write_text(prepare(path.read_text()))
