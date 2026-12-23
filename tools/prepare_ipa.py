#!/usr/bin/env python3
"""Validate an application for the Mi 8 data-partition installer.

Accepts either a decrypted IPA or a .app directory, checks that it is a
well-formed arm64 bundle whose code is not FairPlay-encrypted, extracts it
into DEST/<Name>.app, and makes sure every Mach-O file is executable (the
ZIP permission loss that broke an earlier installation attempt).  The bundle
is not re-signed: the dipper kernel's permissive AMFI accepts ad-hoc or
unsigned code, while an encrypted App Store payload can never be made to run
by copying it.

The tool writes a JSON report next to the prepared bundle.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import plistlib
import shutil
import stat
import struct
import sys
import zipfile
from pathlib import Path

LC_CODE_SIGNATURE = 0x1D
LC_ENCRYPTION_INFO = 0x21
LC_ENCRYPTION_INFO_64 = 0x2C
CPU_TYPE_ARM64 = 0x0100000C
CPU_SUBTYPE_ARM64E = 2


class InvalidApp(Exception):
    pass


def _macho_magic(data: bytes):
    """Return ('thin', le) / ('fat', width) or None."""
    if len(data) < 8:
        return None
    if struct.unpack_from("<I", data, 0)[0] in (0xFEEDFACE, 0xFEEDFACF):
        return "thin", 32
    if struct.unpack_from(">I", data, 0)[0] in (0xCAFEBABE, 0xCAFEBABF):
        return "fat", 64 if struct.unpack_from(">I", data, 0)[0] == 0xCAFEBABF else 32
    return None


def _slice_info(data: bytes, base: int, size: int) -> dict:
    magic = struct.unpack_from("<I", data, base)[0]
    info = {"cputype": struct.unpack_from("<I", data, base + 4)[0],
            "cpusubtype": struct.unpack_from("<I", data, base + 8)[0],
            "cryptid": None, "signed": False, "ncmds": 0}
    if magic not in (0xFEEDFACE, 0xFEEDFACF):
        return info
    ncmds = struct.unpack_from("<I", data, base + 16)[0]
    pos = base + (32 if magic == 0xFEEDFACF else 28)
    end = base + size
    info["ncmds"] = ncmds
    for _ in range(ncmds):
        if pos + 8 > end:
            break
        cmd, cmdsize = struct.unpack_from("<II", data, pos)
        if cmdsize < 8 or pos + cmdsize > end:
            break
        if cmd == LC_ENCRYPTION_INFO or cmd == LC_ENCRYPTION_INFO_64:
            info["cryptid"] = struct.unpack_from("<I", data, pos + 16)[0]
        elif cmd == LC_CODE_SIGNATURE:
            info["signed"] = True
        pos += cmdsize
    return info


def macho_slices(data: bytes):
    """The load-command summary of every slice, or None when data is no Mach-O."""
    kind = _macho_magic(data)
    if kind is None:
        return None
    out = []
    if kind[0] == "thin":
        out.append(_slice_info(data, 0, len(data)))
        return out
    big = ">" if kind[1] == 32 else ">"
    _, width = kind
    nfat = struct.unpack_from(">I", data, 4)[0]
    if nfat == 0 or nfat > 32:
        return []
    entry = 20 if width == 32 else 32
    for i in range(nfat):
        at = 8 + i * entry
        if at + entry > len(data):
            break
        cputype, cpusubtype, offset, size, _align = struct.unpack_from(">IIIII", data, at)
        if offset + size > len(data):
            continue
        one = _slice_info(data, offset, size)
        one.setdefault("cputype", cputype)
        one.setdefault("cpusubtype", cpusubtype)
        out.append(one)
    return out


def bundle_report(app: Path) -> dict:
    info_path = app / "Info.plist"
    if not info_path.is_file():
        raise InvalidApp(f"missing Info.plist in {app.name}")
    try:
        info = plistlib.loads(info_path.read_bytes())
    except Exception as exc:  # malformed bundle is refused before any copy
        raise InvalidApp(f"Info.plist is not a property list: {exc}") from None
    name = info.get("CFBundleIdentifier")
    exe = info.get("CFBundleExecutable")
    if not isinstance(name, str) or not name:
        raise InvalidApp("CFBundleIdentifier is missing")
    if not isinstance(exe, str) or not exe:
        raise InvalidApp("CFBundleExecutable is missing")
    if not (app / exe).is_file():
        raise InvalidApp(f"CFBundleExecutable {exe!r} is not a file in the bundle")

    machos = []
    for path in sorted(p for p in app.rglob("*") if p.is_file() and not p.is_symlink()):
        try:
            data = path.read_bytes()
        except OSError as exc:
            raise InvalidApp(f"cannot read {path}: {exc}") from None
        slices = macho_slices(data)
        if slices is None:
            continue
        rel = str(path.relative_to(app))
        rec = {"path": rel, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(),
               "slices": slices,
               "arm64": any(s["cputype"] == CPU_TYPE_ARM64 for s in slices),
               "arm64e": any(s["cputype"] == CPU_TYPE_ARM64 and
                             (s["cpusubtype"] & 0x00FFFFFF) == CPU_SUBTYPE_ARM64E for s in slices),
               "encrypted": [s["cryptid"] for s in slices
                             if s["cputype"] == CPU_TYPE_ARM64 and s["cryptid"] not in (None, 0)],
               "signed": any(s["signed"] for s in slices)}
        machos.append(rec)

    if not any(m["path"] == exe for m in machos):
        raise InvalidApp(f"CFBundleExecutable {exe!r} is not a Mach-O file")
    bad_enc = [m["path"] for m in machos if m["encrypted"]]
    if bad_enc:
        raise InvalidApp("FairPlay-encrypted Mach-O code (cryptid != 0): " + ", ".join(bad_enc))
    no_arm64 = [m["path"] for m in machos if not m["arm64"]]
    if no_arm64:
        raise InvalidApp("no arm64 slice in: " + ", ".join(no_arm64))
    first = next(m for m in machos if m["path"] == exe)
    if first["arm64e"] and not any(s["cputype"] == CPU_TYPE_ARM64 and
                                   (s["cpusubtype"] & 0x00FFFFFF) != CPU_SUBTYPE_ARM64E
                                   for s in first["slices"]):
        pass  # arm64e only: noted in the report; the caller decides whether to strip PAC
    return {"bundle_id": name, "executable": exe,
            "display_name": info.get("CFBundleDisplayName") or info.get("CFBundleName") or app.stem,
            "version": info.get("CFBundleShortVersionString"), "build": info.get("CFBundleVersion"),
            "minimum_os": info.get("MinimumOSVersion"),
            "files": sum(1 for p in app.rglob("*") if p.is_file()),
            "machos": machos,
            "arm64e_only": [m["path"] for m in machos if m["arm64e"] and not any(
                s["cputype"] == CPU_TYPE_ARM64 and (s["cpusubtype"] & 0x00FFFFFF) != CPU_SUBTYPE_ARM64E
                for s in m["slices"])],
            "unsigned": [m["path"] for m in machos if not m["signed"]]}


def fix_permissions(app: Path) -> int:
    """Make every Mach-O executable (and every file readable) after extraction."""
    changed = 0
    for path in app.rglob("*"):
        if path.is_symlink() or not path.is_file():
            continue
        mode = path.stat().st_mode
        try:
            is_macho = _macho_magic(path.read_bytes()[:16]) is not None
        except OSError:
            is_macho = False
        want = mode | 0o444
        if is_macho:
            want |= 0o111
        if want != mode:
            os.chmod(path, stat.S_IMODE(want))
            changed += 1
    for path in [app, *[p for p in app.rglob("*") if p.is_dir()]]:
        os.chmod(path, stat.S_IMODE(path.stat().st_mode) | 0o555)
    return changed


def extract_ipa(ipa: Path, dest: Path) -> tuple[Path, dict]:
    try:
        z = zipfile.ZipFile(ipa)
    except zipfile.BadZipFile:
        raise InvalidApp(f"{ipa} is not a ZIP/IPA archive") from None
    with z:
        apps = {}
        for n in z.namelist():
            parts = n.split("/")
            if len(parts) >= 3 and parts[0] == "Payload" and parts[1].endswith(".app"):
                apps.setdefault(parts[1], 0)
                apps[parts[1]] += 1
        if len(apps) != 1:
            raise InvalidApp(f"expected exactly one Payload/*.app, found {sorted(apps)}")
        top = next(iter(apps))
        dest.mkdir(parents=True, exist_ok=True)
        target = dest / top
        for info in z.infolist():
            n = info.filename
            if not n.startswith(f"Payload/{top}/"):
                continue
            rel = n[len(f"Payload/{top}/"):]
            if not rel or rel.endswith("/"):
                continue
            if rel.startswith("/") or ".." in Path(rel).parts or "\\" in rel:
                raise InvalidApp(f"unsafe path in IPA: {n!r}")
            out = target / rel
            out.parent.mkdir(parents=True, exist_ok=True)
            with z.open(info) as src, out.open("wb") as dst:
                shutil.copyfileobj(src, dst)
            mode = (info.external_attr >> 16) & 0o7777
            if mode:
                os.chmod(out, mode)
        for p in [target, *[q for q in target.rglob("*") if q.is_dir()]]:
            os.chmod(p, 0o755)
        return target, {"archive": str(ipa), "sha256": hashlib.sha256(ipa.read_bytes()).hexdigest(),
                        "bytes": ipa.stat().st_size, "members": len(z.infolist())}


def prepare(src: Path, dest: Path, report_path: Path | None) -> dict:
    if not src.exists():
        raise InvalidApp(f"input does not exist: {src}")
    dest.mkdir(parents=True, exist_ok=True)
    if src.is_dir():
        if src.suffix != ".app":
            raise InvalidApp("directory input must be a .app bundle")
        target = dest / src.name
        if target.exists():
            raise InvalidApp(f"already staged: {target}")
        shutil.copytree(src, target, symlinks=False)
        source = {"archive": str(src), "kind": "app-directory"}
    else:
        target, source = extract_ipa(src, dest)
    try:
        rep = bundle_report(target)
    except InvalidApp:
        shutil.rmtree(target, ignore_errors=True)
        raise
    rep["changed_modes"] = fix_permissions(target)
    rep.update({"app": str(target), "source": source})
    if report_path:
        report_path.parent.mkdir(parents=True, exist_ok=True)
        report_path.write_text(json.dumps(rep, indent=2, ensure_ascii=False) + "\n")
    return rep


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("input", type=Path, help="IPA or .app directory")
    ap.add_argument("dest", type=Path, help="directory to receive <Name>.app")
    ap.add_argument("--report", type=Path)
    a = ap.parse_args()
    try:
        rep = prepare(a.input, a.dest, a.report)
    except InvalidApp as exc:
        print(f"prepare_ipa: {exc}", file=sys.stderr)
        return 1
    print(json.dumps({k: rep[k] for k in ("bundle_id", "display_name", "executable", "version",
                                          "files", "unsigned", "arm64e_only", "changed_modes")},
                     ensure_ascii=False, indent=2))
    print(f"prepared {rep['app']} ({len(rep['machos'])} Mach-O files)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
