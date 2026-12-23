"""Read the Windows Apple service device list. Never read or write pair records."""
import json
import plistlib
import socket
import struct


def read_exact(stream, count):
    if not 0 <= count <= 1 << 20:
        raise ValueError("invalid message size")
    data = bytearray()
    while len(data) < count:
        part = stream.recv(count - len(data))
        if not part:
            raise EOFError("service closed")
        data.extend(part)
    return bytes(data)


def mux(stream, message, tag, **args):
    payload = plistlib.dumps(dict(MessageType=message, ClientVersionString="mi8-check",
                                 ProgName="mi8-check", kLibUSBMuxVersion=3, **args))
    stream.sendall(struct.pack("<4I", 16 + len(payload), 1, 8, tag) + payload)
    size, version, kind, reply = struct.unpack("<4I", read_exact(stream, 16))
    if (version, kind, reply) != (1, 8, tag):
        raise ValueError("unexpected usbmux response")
    return plistlib.loads(read_exact(stream, size - 16))


def check():
    with socket.create_connection(("127.0.0.1", 27015), timeout=5) as stream:
        devices = mux(stream, "ListDevices", 1)["DeviceList"]
        wired = [d for d in devices if d["Properties"].get("ConnectionType") == "USB"]
        result = {"usb_devices": len(wired)}
        if len(wired) != 1 or wired[0]["Properties"].get("ProductID") != 0x12a8:
            return result
        response = mux(stream, "Connect", 2, DeviceID=wired[0]["DeviceID"],
                       PortNumber=socket.htons(62078))
        result["connect_62078"] = response["Number"]
        if response["Number"] == 0:
            for key in ("QueryType", "ProductVersion", "DeviceName"):
                query = dict(Label="mi8-check", Request="QueryType")
                if key != "QueryType":
                    query.update(Request="GetValue", Key=key)
                try:
                    request = plistlib.dumps(query)
                    stream.sendall(struct.pack(">I", len(request)) + request)
                    size, = struct.unpack(">I", read_exact(stream, 4))
                    reply = plistlib.loads(read_exact(stream, size))
                except (EOFError, OSError, ValueError, plistlib.InvalidFileException) as exc:
                    result[key + "_error"] = type(exc).__name__
                    break
                if key == "QueryType":
                    result["lockdownd"] = reply.get("Type") == "com.apple.mobile.lockdown"
                    if not result["lockdownd"]:
                        break
                    continue
                result[key + "_readable"] = bool(reply.get("Value"))
                if reply.get("Error"):
                    result[key + "_error"] = reply["Error"]
        return result


if __name__ == "__main__":
    print(json.dumps(check()))
