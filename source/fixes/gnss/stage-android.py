"""Copy the Android 29 GNSS runtime dependency closure from read-only TWRP mounts."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess


def elf_needed(path):
    data = path.read_bytes()
    if data[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<H", data, 18)[0] != 183:
        raise ValueError(f"not a little-endian AArch64 ELF: {path}")
    phoff = struct.unpack_from("<Q", data, 32)[0]
    entsize, count = struct.unpack_from("<HH", data, 54)
    segments = [struct.unpack_from("<IIQQQQQQ", data, phoff + i * entsize) for i in range(count)]
    dynamic = next((seg for seg in segments if seg[0] == 2), None)
    if dynamic is None:
        return []
    entries = []
    for at in range(dynamic[2], dynamic[2] + dynamic[5], 16):
        tag, value = struct.unpack_from("<QQ", data, at)
        if tag == 0:
            break
        entries.append((tag, value))
    strings = next(value for tag, value in entries if tag == 5)
    load = next(seg for seg in segments if seg[0] == 1 and seg[3] <= strings < seg[3] + seg[5])
    start = load[2] + strings - load[3]
    return [data[start + value:data.index(b"\0", start + value)].decode("ascii")
            for tag, value in entries if tag == 1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--adb", required=True)
    parser.add_argument("--inputs", required=True, type=Path)
    parser.add_argument("--root", required=True, type=Path)
    args = parser.parse_args()
    root = args.root.resolve()
    root.mkdir(parents=True, exist_ok=True)
    adb = [args.adb]

    def shell(command):
        return subprocess.check_output(adb + ["shell", command], text=True).strip()

    if shell("getprop ro.product.device") != "dipper":
        raise SystemExit("expected dipper recovery")
    mounts = shell("mount")
    for mount in ("/tmp/mi8-system-ro", "/tmp/mi8-gnss-ro"):
        rows = [row for row in mounts.splitlines() if f" on {mount} " in row or f" {mount} " in row]
        if not rows or not any(re.search(r"[,(]ro[,)]", row) or " ro," in row for row in rows):
            raise SystemExit(f"required read-only mount not found: {mount}")

    system = "/tmp/mi8-system-ro/system"
    vendor = "/tmp/mi8-gnss-ro"
    directories = [
        (system + "/apex/com.android.runtime.release/lib64/bionic", "system/apex/com.android.runtime.release/lib64/bionic"),
        (system + "/apex/com.android.runtime.release/lib64", "system/apex/com.android.runtime.release/lib64"),
        (system + "/lib64", "system/lib64"),
        (system + "/lib64/vndk-sp-29", "system/lib64/vndk-sp-29"),
        (system + "/lib64/vndk-29", "system/lib64/vndk-29"),
        (vendor + "/lib64", "vendor/lib64"),
        (vendor + "/lib64/hw", "vendor/lib64/hw"),
    ]

    def pull(remote, relative):
        target = root / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        if not target.is_file():
            partial = target.with_name(target.name + ".part")
            subprocess.run(adb + ["pull", remote, str(partial)], check=True)
            partial.replace(target)
        return target

    for name in ("lhd", "glgps", "SensorHub.patch"):
        target = root / "vendor" / ("firmware" if name.endswith(".patch") else "bin") / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(args.inputs / name, target)
    linker = pull(system + "/apex/com.android.runtime.release/bin/linker64", "system/bin/linker64")
    pending = [linker, root / "vendor/bin/lhd", root / "vendor/bin/glgps"]
    resolved = {}
    manifest = {}
    while pending:
        path = pending.pop()
        rel = str(path.relative_to(root)).replace("\\", "/")
        if rel in manifest:
            continue
        deps = elf_needed(path)
        manifest[rel] = {"sha256": hashlib.sha256(path.read_bytes()).hexdigest(), "needed": deps}
        for library in deps:
            if library in resolved:
                continue
            if not re.fullmatch(r"[A-Za-z0-9_.+@-]+\.so(?:\.[0-9]+)*", library):
                raise ValueError(f"unexpected ELF dependency: {library}")
            candidates = list(directories)
            if library == "libhidlbase.so":
                # Prior TWRP retest confirmed the stock system copy has media errors.
                candidates.insert(0, (system + "/lib64/vndk-sp-29", "system/lib64/vndk-sp-29"))
            command = "for f in " + " ".join(f"{d}/{library}" for d, _ in candidates) + "; do if test -f \"$f\"; then printf '%s\\n' \"$f\"; fi; done"
            present = shell(command).splitlines()
            selected = next(((d, relative) for d, relative in candidates if f"{d}/{library}" in present), None)
            if selected is None:
                raise RuntimeError(f"missing Android library {library} required by {rel}")
            directory, relative = selected
            resolved[library] = pull(f"{directory}/{library}", f"{relative}/{library}")
            pending.append(resolved[library])

    # Reclassify these placeholders as the dedicated guest devices in LinuxKit.
    for name in ("ttyBCM", "bbd_control", "mi8-gnss-standby", "null", "zero", "random", "urandom", "tty", "console", "ptmx"):
        target = root / "dev" / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.touch(exist_ok=True)
    for directory in ("proc", "dev/pts", "tmp/mi8-lhd", "data", "system/etc", "apex/com.android.runtime"):
        (root / directory).mkdir(parents=True, exist_ok=True)
    lhd_conf = (args.inputs / "lhd-ram.conf").read_text(encoding="utf-8")
    lhd_conf = re.sub(r"(?m)^GpioNStdbyPath=.*$", "GpioNStdbyPath=/dev/mi8-gnss-standby", lhd_conf)
    lhd_conf = re.sub(r"(?m)^LhePatch=.*$", "LhePatch=/vendor/firmware/SensorHub.patch", lhd_conf)
    (root / "vendor/lhd.conf").write_text(lhd_conf, encoding="utf-8", newline="\n")
    gps = (args.inputs / "gps-ram.xml").read_text(encoding="utf-8")
    gps = gps.replace('SuplEnable="true"', 'SuplEnable="false"').replace('HttpSyncLto="true"', 'HttpSyncLto="false"')
    gps = gps.replace('SensorsEnable="true"', 'SensorsEnable="false"')
    (root / "vendor/gps.xml").write_text(gps, encoding="utf-8", newline="\n")
    # Android's first-stage linker also expects an APEX path for Bionic.
    manifest["vendor/firmware/SensorHub.patch"] = {
        "sha256": hashlib.sha256((root / "vendor/firmware/SensorHub.patch").read_bytes()).hexdigest()}
    (root.parent / "android-runtime-manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"Staged {len(manifest)} verified ELF/firmware inputs.")


if __name__ == "__main__":
    main()
