"""Watch Windows' Apple Mobile Device service for this phone and check a session.

Default mode is read-only.  --pair asks Apple's installed MobileDevice library
to start *formal* pairing, which may show "Trust This Computer" on the phone:
tap Trust on the phone while this probe is waiting.  This tool never opens or
edits pairing-record, certificate or key files itself and prints no values,
serials or pairing data.  Exit 0: observed device; 2: paired session and both
values readable; 1: no matching device; 3: pairing/session returned an error.
"""
import argparse
import ctypes as c
import json
import os
from pathlib import Path
import socket
import sys
import time

from mi8_apple_check import mux

P = c.c_void_p
I = c.c_uint32
PREFIX = Path(r"C:\Program Files\Common Files\Apple\Mobile Device Support")


def bind(lib, name, restype, *argtypes):
    fn = getattr(lib, name)
    fn.argtypes = argtypes
    fn.restype = restype
    return fn


class Event(c.Structure):
    _fields_ = [("device", P), ("message", I)]


def matching_phone(dev, connection_id):
    """Only proceed when the Windows usbmux list has exactly this one phone."""
    try:
        with socket.create_connection(("127.0.0.1", 27015), 2) as stream:
            devices = mux(stream, "ListDevices", 1)["DeviceList"]
        wired = [d for d in devices if d["Properties"].get("ConnectionType") == "USB"]
        return (len(wired) == 1 and wired[0]["Properties"].get("ProductID") == 0x12a8 and
                wired[0]["DeviceID"] == connection_id(dev))
    except (OSError, ValueError, KeyError, EOFError):
        return False


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--wait", type=float, default=20, help="seconds to observe (default 20)")
    ap.add_argument("--pair", action="store_true", help="ask the Apple service to pair the phone")
    ap.add_argument("--pair-wait", type=float, default=None,
                    help="with --pair, keep asking for this many seconds while the phone is locked (default 120)")
    args = ap.parse_args()
    if args.pair_wait is None:
        args.pair_wait = 120 if args.pair else 0
    sys.stdout.reconfigure(line_buffering=True)

    directory = os.add_dll_directory(str(PREFIX))
    md = c.CDLL(str(PREFIX / "MobileDevice.dll"))
    cf = c.CDLL(str(PREFIX / "CoreFoundation.dll"))
    subscribe = bind(md, "AMDeviceNotificationSubscribe", I, P, I, I, P, P)
    unsubscribe = bind(md, "AMDeviceNotificationUnsubscribe", I, P)
    connect = bind(md, "AMDeviceConnect", I, P)
    disconnect = bind(md, "AMDeviceDisconnect", I, P)
    is_paired = bind(md, "AMDeviceIsPaired", I, P)
    pair = bind(md, "AMDevicePair", I, P)
    validate = bind(md, "AMDeviceValidatePairing", I, P)
    start = bind(md, "AMDeviceStartSession", I, P)
    stop = bind(md, "AMDeviceStopSession", I, P)
    copy_value = bind(md, "AMDeviceCopyValue", P, P, P, P)
    connection_id = bind(md, "AMDeviceGetConnectionID", I, P)
    cf_release = bind(cf, "CFRelease", None, P)
    cf_string = bind(cf, "CFStringCreateWithCString", P, P, c.c_char_p, I)
    try:
        run_loop = bind(cf, "CFRunLoopRunInMode", I, P, c.c_double, c.c_bool)
        run_mode = P.in_dll(cf, "kCFRunLoopDefaultMode")
    except (AttributeError, ValueError):
        run_loop = run_mode = None

    seen = []

    @c.CFUNCTYPE(None, c.POINTER(Event), P)
    def notify(event, _context):
        msg = event.contents.message
        if msg == 1:
            seen.append(event.contents.device)
            print(json.dumps({"event": "attached"}), flush=True)
        elif msg == 2:
            print(json.dumps({"event": "detached"}), flush=True)

    subscription = P()
    rc = subscribe(notify, 0, 0, None, c.byref(subscription))
    print(json.dumps({"subscribe_return": hex(rc)}), flush=True)
    if rc != 0:
        return 3

    def pump(seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if run_loop is not None and run_mode is not None:
                run_loop(run_mode, 0.1, False)
            else:
                time.sleep(0.1)
            for dev in seen:
                if matching_phone(dev, connection_id):
                    return dev
            if not seen and time.monotonic() >= end:
                break
        return None

    device = pump(args.wait)
    if device is None:
        print(json.dumps({"matching_device": False, "device_events": len(seen)}), flush=True)
        unsubscribe(subscription)
        return 1
    dev = device
    result = {"matching_device": True, "connection_id_present": bool(connection_id(dev))}
    rc = connect(dev)
    result["connect_return"] = hex(rc)
    if rc != 0:
        print(json.dumps(result), flush=True)
        unsubscribe(subscription)
        return 3

    def finish():
        try:
            stop(dev)
        except Exception:
            pass
        disconnect(dev)
        print(json.dumps(result), flush=True)
        unsubscribe(subscription)

    paired = bool(is_paired(dev))
    result["paired_before"] = paired
    if not paired and args.pair:
        end = time.monotonic() + args.pair_wait
        attempts = 0
        while True:
            attempts += 1
            prc = pair(dev)
            result["pair_return_last"] = hex(prc)
            result["pair_attempts"] = attempts
            print(json.dumps({"event": "pair_attempt", "attempt": attempts,
                              "return": hex(prc)}), flush=True)
            if prc == 0 or is_paired(dev):
                break
            if time.monotonic() >= end:
                break
            # A locked phone answers PasswordProtected until the user unlocks it.
            time.sleep(3)
        paired = bool(is_paired(dev))
    elif not paired:
        print(json.dumps({"event": "not_paired_no_pair_requested"}), flush=True)
    result["paired"] = paired
    if not paired:
        finish()
        return 3

    vrc = validate(dev)
    result["validate_return"] = hex(vrc)
    if vrc != 0:
        finish()
        return 3
    src = start(dev)
    result["start_session_return"] = hex(src)
    if src != 0:
        finish()
        return 3
    try:
        for key in (b"ProductVersion", b"DeviceName"):
            k = cf_string(None, key, 0x08000100)
            v = copy_value(dev, None, k) if k else None
            result[key.decode() + "_readable"] = bool(v)
            if v:
                cf_release(v)
            if k:
                cf_release(k)
    finally:
        finish()
    if not (result.get("ProductVersion_readable") and result.get("DeviceName_readable")):
        return 3
    return 2


if __name__ == "__main__":
    sys.exit(main())
