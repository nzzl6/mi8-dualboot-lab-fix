"""Adapt the reference usbmux daemon to register only this phone's UDID.

The daemon itself (TCP-like USB flows, the Lockdown request_pair nudge and
diagnostics) is the one proven on iOS 16.5.  Never substitute a fixed serial.
"""
from pathlib import Path
import sys

src, dst = map(Path, sys.argv[1:])
s = src.read_text()

old = '''\tport = open("/dev/hakios-usb", O_RDWR);
\tif (port < 0) {
\t\tsay("no /dev/hakios-usb (%s): the kernel has not got the controller (usb=3)", strerror(errno));
\t\treturn 0;
\t}
\tmemset(&ask, 0, sizeof(ask));
\tif (udid(ask.serial, sizeof(ask.serial)) != 0) {
\t\tsay("no UniqueDeviceID from MobileGestalt: the port shows the phone's serial instead");
\t\tstrlcpy(ask.serial, "hakios-alioth", sizeof(ask.serial));
\t}
\tif (ioctl(port, HAKIOS_USB_IPHONE, &ask) != 0 && errno != EALREADY) {
\t\tsay("the kernel will not show an iPhone (%s): not usb=3?", strerror(errno));
\t\treturn 0;
\t}
\tsay("an iPhone to the computer, serial %s: waiting for its usbmux", ask.serial);'''
new = '''\tport = open("/dev/hakios-usb", O_RDWR);
\tif (port < 0) {
\t\tsay("no /dev/hakios-usb (%s): the kernel has not got the controller (usb=3)", strerror(errno));
\t\treturn 1;
\t}
\tmemset(&ask, 0, sizeof(ask));
\tif (udid(ask.serial, sizeof(ask.serial)) != 0 ||
\t    !ask.serial[0] || strspn(ask.serial, "0123456789abcdefABCDEF-") != strlen(ask.serial)) {
\t\tsay("no usable system UniqueDeviceID; refusing USB registration");
\t\treturn 1;
\t}
\tif (ioctl(port, HAKIOS_USB_IPHONE, &ask) != 0 && errno != EALREADY) {
\t\tsay("the kernel will not show an iPhone (%s): not usb=3?", strerror(errno));
\t\treturn 0;
\t}
\tsay("mi8usb: waiting for host usbmux");'''
if s.count(old) != 1:
    raise ValueError("reference usbmux registration block not found")
s = s.replace(old, new)
for marker in ('notify_post("com.apple.mobile.lockdown.request_pair")',
               'PasswordProtected', 'PairingDialogResponsePending'):
    if marker not in s:
        raise ValueError("reference usbmux lacks " + marker)
dst.write_text(s)
