#!/usr/bin/env bash
# Build a dipper boot candidate that installs one decrypted IPA/.app bundle
# into the persistent APFS data partition (/private/var/RedwoodApps) and
# union-mounts that directory over /Applications at every boot.
#
#   bash wsl/build-app-install.sh APP.ipa|APP.app OUT_DIR
#
# OUT_DIR must not exist.  It receives the init, root.apfs, both XNUP payloads
# (with and without the host USB wait), the Android boot candidate and logs.
# Nothing is written to the phone here.
set -euo pipefail
app_in="$(realpath "${1:?usage: build-app-install.sh APP.ipa|APP.app OUT_DIR}")"
out="$(realpath -m "${2:?output directory}")"
project="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
port="${DIPPER_PROJECT_ROOT:-$HOME/dipper-xnu}"
k="$port/work/hackios"
base_root="${MI8_ROOT_BASE:-$port/work/runs/20261219-compass-fix/root.final}"
kernel="${MI8_KERNEL:-$project/local/runs/20261219-compass-fix/kernel}"
flashboot="${MI8_FLASHBOOT:-$project/local/build/flashboot.apfs}"
wrapper="${MI8_WRAPPER:-$project/local/build/boot-r4-bt5-wrapper.img}"
uefi="${MI8_UEFI:-$project/local/build/direct.fd}"
base_boot="${MI8_BASE_BOOT:-$project/local/runs/20261219-compass-fix/boot-dipper-compass-fix.img}"
base_payload="${MI8_BASE_PAYLOAD:-$project/local/runs/20261219-compass-fix/payload.bin}"
for p in "$app_in" "$base_root" "$kernel" "$flashboot" "$wrapper" "$uefi" "$base_boot" "$base_payload"; do
    test -e "$p" || { echo "missing input: $p" >&2; exit 2; }
done
if [ -e "$out" ]; then
    echo "refusing to overwrite $out" >&2
    exit 2
fi
mkdir -p "$port/work/runs"
tmp="$(mktemp -d "$port/work/runs/mi8-app-install.XXXXXXXX")"
trap 'rm -rf "$tmp"' EXIT
export PATH="$k/xnu-deps/host/bin:/usr/lib/llvm-21/bin:/usr/local/bin:/usr/bin:/bin"
export THEOS="${THEOS:-$port/local/theos}"
mkdir -p "$out"

# --- what is being installed -------------------------------------------------
python3 "$project/tools/prepare_ipa.py" "$app_in" "$tmp/appstage" \
    --report "$out/app-report.json" > "$out/prepare-ipa.log" 2>&1
appdir="$(find "$tmp/appstage" -maxdepth 1 -type d -name '*.app' -print -quit)"
test -n "$appdir"
appname="$(basename "$appdir")"
echo "prepared $appname"

# --- the boot image's root: compass-fix root + appstage + new init ----------
# MI8_STAGE_APP=0 builds the follow-up image that carries no application at all
# in its RAM boot volume: the bundle already installed in /private/var is then
# reached only through the data-partition union mount.
stage_app="${MI8_STAGE_APP:-1}"
cp -a "$base_root" "$tmp/root"
if [ "$stage_app" = 1 ]; then
    mkdir -p "$tmp/root/appstage"
    cp -a "$appdir" "$tmp/root/appstage/$appname"
else
    rm -rf "$tmp/root/appstage"
    echo "MI8_STAGE_APP=0: boot volume carries no application; data-partition store only"
fi

(
    cd "$k/userland"
    python3 "$project/source/fixes/storage/prepare-init.py" src/init.c "$tmp/init.c"
    python3 "$project/source/fixes/apps/prepare-init-apps.py" "$tmp/init.c" "$tmp/init.c"
    xnu-clang -arch arm64 -Os -static -nostdlib -ffreestanding -fno-stack-protector \
        -fno-builtin -Wall -Wextra -Ilibmini -Wl,-e,_start -Wl,-pagezero_size,0x100000000 \
        -o "$tmp/init" "$tmp/init.c" obj/mini.o obj/start.o
) > "$out/init-build.log" 2>&1
install -m 0755 "$tmp/init" "$tmp/root/sbin/init"
grep -Fq 'RedwoodApps' "$tmp/root/sbin/init" || { echo "new init lacks RedwoodApps" >&2; exit 3; }
cp "$tmp/root/sbin/init" "$out/init"
cp "$tmp/init.c" "$out/init-patched.c"

# --- root.apfs (the redwood boot volume) ------------------------------------
(
    cd "$k/tools/apfs"
    python3 mkapfs.py -z --plain fw -o "$out/root.apfs" "redwood=$tmp/root"
) > "$out/root-apfs.log" 2>&1

# --- the exact compass-fix cmdline (persistent var APFS, not RAMFS) --------
python3 - "$base_payload" "$out/cmdline.txt" <<'PY'
import struct, sys
raw = open(sys.argv[1], "rb").read()
pos = 8
while pos + 24 <= len(raw):
    name, size, res = struct.unpack_from("<16sII", raw, pos)
    pos += 24
    if not name[0]:
        break
    key = name.rstrip(b"\0").decode()
    if key == "cmdline":
        text = raw[pos:pos + size].rstrip(b"\0").decode()
        open(sys.argv[2], "w").write(text + "\n")
        print(text)
        break
    pos += size + (-size % 16)
else:
    raise SystemExit("no cmdline entry")
PY
args="$(cat "$out/cmdline.txt")"
case " $args " in *" var_apfs=1 "*) ;; *) echo "cmdline lost var_apfs=1" >&2; exit 4;; esac
case " $args " in *" ufs_write=1 "*) ;; *) echo "cmdline lost ufs_write=1" >&2; exit 4;; esac

# --- XNUP payloads -----------------------------------------------------------
(
    cd "$k/xnuloader"
    python3 mkpayload.py --usb -o "$out/payload-usb.bin" \
        "kernel=$kernel" "ramdisk=$out/root.apfs" "boot=$flashboot" --cmdline "$args"
) > "$out/payload-usb.log"
python3 "$project/local/scripts/finalize_payload.py" "$out/payload-usb.bin" "$out/payload.bin" \
    > "$out/finalize-payload.log"

# --- the patched Linux kernel the compass-fix boot was composed with --------
python3 - "$base_boot" "$base_payload" "$out/patched-linux-kernel.bin" <<'PY'
import gzip, hashlib, struct, sys
d = open(sys.argv[1], "rb").read()
ks = struct.unpack_from("<I", d, 8)[0]
dtb_len = 30355119
bundle = gzip.decompress(d[4096:4096 + ks][:-dtb_len])
payload_len = len(open(sys.argv[2], "rb").read())
patched = bundle[:len(bundle) - 0x700000 - payload_len]
assert len(patched) == 42176520, len(patched)
open(sys.argv[3], "wb").write(patched)
print(hashlib.sha256(patched).hexdigest())
PY
test "$(sha256sum "$out/patched-linux-kernel.bin" | cut -d' ' -f1)" = \
    "d2e6a11623d4c17b87af3e5538e2216fab284a818def5565d08b2a626ae86479"

# --- compose the Android boot candidate -------------------------------------
python3 "$project/local/scripts/repack_boot.py" \
    --wrapper "$wrapper" --patched "$out/patched-linux-kernel.bin" --firmware "$uefi" \
    --payload "$out/payload.bin" --out "$out/boot-dipper-app.img" \
    --report "$out/boot-repack-report.json" > "$out/repack.log"
sha256sum "$out/boot-dipper-app.img" "$out/root.apfs" "$out/payload.bin" "$out/payload-usb.bin" \
    > "$out/SHA256SUMS"
echo "built $out/boot-dipper-app.img"
