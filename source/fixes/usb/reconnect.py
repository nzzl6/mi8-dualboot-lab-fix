"""Apply the dipper EFI reconnect overlay to a private build copy."""
from pathlib import Path
import sys

def prepare(src):
    start = src.index("static int64_t\nusb_wait(uint8_t endpoint)")
    poll = src.index("static void\nusb_poll_command(void)\n{", start)
    end = src.index("static void\nusb_command_loop(void)", poll)
    head, body, block = src[:start], src[start:poll], src[poll:end]
    assert body.count("static int usb_rx_queued;") == 1
    body = body.replace("static int usb_rx_queued;", "")
    old = "usb_connected = (data.device_state == UsbDeviceStateConnected);"
    assert body.count(old) == block.count(old) == 1
    head += r'''
static int usb_rx_queued;
static uint64_t usb_retry_at;
static unsigned usb_failures, usb_notes;

static void
mi8_usb_state(int connected)
{
    usb_connected = connected;
    usb_rx_queued = 0;
    usb_retry_at = 0;
    usb_failures = 0;
    if (usb_notes++ < 32)
        print("mi8usb: connected=%d\n", (uint64_t)connected);
}

static void
mi8_usb_retry(void)
{
    if (usb_failures < 6)
        usb_failures++;
    usb_retry_at = READ_SYSREG(CNTVCT_EL0) +
        (READ_SYSREG(CNTFRQ_EL0) / 100) * (1u << usb_failures);
    if (usb_notes++ < 32)
        print("mi8usb: receive backoff=%d\n", (uint64_t)usb_failures);
}
'''
    change = "mi8_usb_state(data.device_state == UsbDeviceStateConnected);"
    body = body.replace(old, change)
    i = block.index("\tif (!usb_rx_queued && usb_connected")
    j = block.index("\tUSB->handle_event", i)
    block = block[:i] + block[j:]
    block = block.replace(old + "\n\t\tusb_rx_queued = 0;", change)
    assert old not in block
    i = block.index("\tif (msg != UsbDeviceEventTransferNotification")
    j = block.index("\tn = data.transfer.bytes_completed", i)
    block = block[:i] + r'''
    /* A rejected submission is not evidence of physical disconnect. */
    if (msg != UsbDeviceEventTransferNotification || data.transfer.endpoint_index != USB_EP_OUT) {
        if (usb_connected && !usb_rx_queued && READ_SYSREG(CNTVCT_EL0) >= usb_retry_at) {
            if (EFI_ERROR(USB->send(USB_EP_OUT, 511, usb_rx_buf))) {
                mi8_usb_retry();
            } else {
                usb_rx_queued = 1;
            }
        }
        return;
    }
    if (!usb_connected || !usb_rx_queued)
        return;
    usb_rx_queued = 0;
    if (data.transfer.status != UsbDeviceTransferStatusCompleteOK ||
        data.transfer.bytes_completed == 0 || data.transfer.bytes_completed >= sizeof(cmd)) {
        mi8_usb_retry();
        return;
    }
    usb_failures = 0;
    usb_retry_at = 0;
''' + block[j:]
    return head + body + block + src[end:]

if __name__ == "__main__":
    path = Path(sys.argv[1])
    path.write_text(prepare(path.read_text()))
