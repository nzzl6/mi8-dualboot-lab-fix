#!/usr/bin/env bash
set -euo pipefail
project="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
fix="$project/source/fixes"
here="$fix/storage"
upstream="$fix"
cd "${DIPPER_PROJECT_ROOT:-$project/source/dipper-xnu}"
mkdir -p work/runs
export PATH=/usr/lib/llvm-21/bin:/usr/local/bin:/usr/bin:/bin
export DSYMUTIL=/usr/lib/llvm-21/bin/dsymutil
export THEOS="${THEOS:-$PWD/local/theos}"
src="$PWD/work/hackios/xnu-src/xnu-8796.121.2"
run="$(mktemp -d "$PWD/work/runs/dipper-var-kernel.XXXXXXXX")"
printf 'Working directory: %s\n' "$run"
exec 9>"$PWD/work/runs/dipper-var-apfs-build.lock"
flock -n 9
cp -a "$src/bsd/miscfs/apfs" "$run/apfs-original"
cp "$src/bsd/conf/files" "$run/files"
cp "$src/bsd/vfs/vfs_conf.c" "$run/vfs_conf.c"
cp "$src/bsd/dev/redwood_ufs.c" "$run/redwood_ufs.c"
if [[ "${MI8_SHENG_UFS_COMPLETION:-0}" == 1 ]]; then
    cp "$src/bsd/dev/redwood_ufshc.c" "$run/redwood_ufshc.c"
fi
power_files=(bsd/dev/mi8_hostsvc.c bsd/dev/mi8_hostsvc.h bsd/dev/mi8_audio.c bsd/dev/mi8_audio_smmu.c bsd/dev/mi8_audio_smmu.h bsd/dev/redwood_mic.c bsd/dev/mi8_glink.c bsd/dev/mi8_glink.h bsd/dev/mi8_rproc.c bsd/kern/kern_shutdown.c bsd/kern/kern_xxx.c bsd/vfs/vfs_subr.c bsd/netinet/tcp_usrreq.c osfmk/arm64/psci_smp.c osfmk/arm64/loader_return.c)
for file in "${power_files[@]}"; do
    cp "$src/$file" "$run/${file##*/}"
done

restore() {
    if [[ -f "$run/usb-installed" ]]; then
        cp "$run/iokit-files" "$src/iokit/conf/files"
        rm -f -- "$src"/bsd/dev/{mi8_usb.c,mi8_dwc3.c,hakios.dwc3.h,hakios.dwc3regs.h} "$src/iokit/Kernel/Mi8USBMux.cpp"
    fi
    if [[ "${MI8_GNSS_STAGE2:-0}" == 1 && -f "$run/gnss-overlay-installed" ]]; then
        rm -f -- "$src/bsd/dev/mi8_gnss_geni_spi.c" "$src/bsd/dev/mi8_gnss_geni_spi.h" \
            "$src/bsd/dev/mi8_gnss_bcm_ssi.c" "$src/bsd/dev/mi8_gnss_bcm_ssi.h" \
            "$src/bsd/dev/mi8_gnss_bcm_link.c" "$src/bsd/dev/mi8_gnss_bcm_link.h"
    fi
    for file in "${power_files[@]}"; do
        cp "$run/${file##*/}" "$src/$file"
    done
    cp "$run/files" "$src/bsd/conf/files"
    cp "$run/vfs_conf.c" "$src/bsd/vfs/vfs_conf.c"
    cp "$run/redwood_ufs.c" "$src/bsd/dev/redwood_ufs.c"
    if [[ -f "$run/redwood_ufshc.c" ]]; then
        cp "$run/redwood_ufshc.c" "$src/bsd/dev/redwood_ufshc.c"
    fi
    for f in "$upstream"/apfs/apfs*.[ch]; do
        name="${f##*/}"
        if [[ -f "$run/apfs-original/$name" ]]; then
            cp "$run/apfs-original/$name" "$src/bsd/miscfs/apfs/$name"
        else
            rm -f -- "$src/bsd/miscfs/apfs/$name"
        fi
    done
}
trap restore EXIT
if [[ "${MI8_LARGE_BOOT_LOG:-0}" == 1 ]]; then
    logsrc="$src/osfmk/arm64/loader_return.c"
    grep -Fxq '#define LOADER_LOG_SIZE (1536 * 1024)' "$logsrc"
    grep -Fxq '#define LOADER_LOG_RING (1024 * 1024)' "$logsrc"
    sed -i -e 's/^#define LOADER_LOG_SIZE .*/#define LOADER_LOG_SIZE (8704 * 1024)/' \
           -e 's/^#define LOADER_LOG_RING .*/#define LOADER_LOG_RING (8192 * 1024)/' "$logsrc"
fi
cp "$upstream"/apfs/apfs*.[ch] "$src/bsd/miscfs/apfs/"

python3 - "$src" <<'PY'
from pathlib import Path
import sys

src = Path(sys.argv[1])

def add_after(path, anchor, extra):
    source = path.read_text()
    if source.count(anchor) != 1:
        raise ValueError(f"Expected one match for {anchor!r} in {path}")
    path.write_text(source.replace(anchor, anchor + extra))

add_after(src / "bsd/conf/files", "bsd/miscfs/apfs/apfs_write.c\t\toptional apfs\n",
    "".join(f"bsd/miscfs/apfs/{name}.c\t\toptional apfs\n"
            for name in ("apfs_node", "apfs_w", "apfs_bt", "apfs_fsw", "apfs_rw")))
conf = src / "bsd/vfs/vfs_conf.c"
source = conf.read_text()
old = 'vfc_name = "apfs",'
start = source.index(old)
flags = "\t\t.vfc_flags = MNT_LOCAL | MNT_RDONLY,"
before, after = source[:start], source[start:]
if not after[:400].count(flags):
    raise ValueError("Expected the read-only APFS registration flag")
conf.write_text(before + after.replace(flags, "\t\t.vfc_flags = MNT_LOCAL,", 1))
add_after(conf, "extern const struct vnodeopv_desc apfs_vnodeop_opv_desc;\n",
    "extern const struct vnodeopv_desc apfs_rw_vnodeop_opv_desc;\n")
add_after(conf, "\t&apfs_vnodeop_opv_desc,\n", "\t&apfs_rw_vnodeop_opv_desc,\n")
rw = src / "bsd/miscfs/apfs/apfs_rw.c"
source = rw.read_text()
declaration = "extern bool hakios_vm_privileged(void);\n"
if source.count(declaration) != 1 or source.count("hakios_vm_privileged()") != 1:
    raise ValueError("Unexpected APFS pageout interface")
rw.write_text(source.replace(declaration, "").replace("hakios_vm_privileged()", "is_vm_privileged()"))
vfsops = src / "bsd/miscfs/apfs/apfs_vfsops.c"
source = vfsops.read_text()
anchor = "\tif (error == 0 && rw && !vfs_isrdonly(mp)) {"
if source.count(anchor) != 1:
    raise ValueError("Expected one opt-in APFS write-mount dispatch")
source = source.replace(anchor, """\tif (error == 0 && rw &&
\t    (vfs_isrdonly(mp) || strcmp(path, "/dev/ufs_darwin_var") != 0)) {
\t\terror = EROFS;
\t}
""" + anchor)
vfsops.write_text(source)
PY
python3 "$here/prepare-ufs.py" "$src/bsd/dev/redwood_ufs.c"
if [[ "${MI8_SHENG_UFS_COMPLETION:-0}" == 1 ]]; then
    python3 "$here/prepare-sheng-ufs.py" "$src/bsd/dev/redwood_ufshc.c"
fi
python3 "$fix/shutdown.py" "$src"

mic=$fix/audio
cp "$fix/audio/mi8_glink.c" "$src/bsd/dev/mi8_glink.c"
cp "$fix/audio/mi8_glink.h" "$src/bsd/dev/mi8_glink.h"
python3 "$mic/apply-mic.py" "$src" "$mic"
python3 "$mic/overlay-capture.py" "$src" "$mic"
python3 "$mic/fix-capture.py" "$src"
python3 "$mic/overlay-duplex.py" "$src"
# Compass: bounded SLPI sensor-PD service, FastRPC host-file listener and
# IOHID accelerometer/magnetometer delivery.  Keep the injected source in the
# same trap-protected transaction as the shutdown/audio overlays.
python3 "$fix/motion/apply.py" "$src"
# Camera: dormant staged probe (only runs when mi8_camera_stage=1..3 is passed).
# GPIO75 is mapped through TLMM EAST per the working Bergamota pin table.
python3 "$fix/camera/apply.py" "$src"
if [[ "${MI8_GNSS_STAGE2:-0}" == 1 ]]; then
    test ! -e "$src/bsd/dev/mi8_gnss_geni_spi.c"
    test ! -e "$src/bsd/dev/mi8_gnss_geni_spi.h"
    test ! -e "$src/bsd/dev/mi8_gnss_bcm_ssi.c"
    test ! -e "$src/bsd/dev/mi8_gnss_bcm_ssi.h"
    test ! -e "$src/bsd/dev/mi8_gnss_bcm_link.c"
    test ! -e "$src/bsd/dev/mi8_gnss_bcm_link.h"
    touch "$run/gnss-overlay-installed"
    python3 "$fix/gnss/apply-xnu.py" "$src"
fi
cc -std=c11 -Wall -Wextra -Werror -DMI8_SMMU_HOST_TEST -I"$src/tools/tests" -I"$src/bsd/dev" "$mic/test-duplex-smmu.c" "$src/bsd/dev/mi8_audio_smmu.c" -o "$run/test-duplex-smmu"
"$run/test-duplex-smmu" >"$run/host-duplex-smmu.log"
cc -std=c11 -O1 -g -Wall -Wextra -Werror -Wno-unused-function -Wno-misleading-indentation \
    -fsanitize=address,undefined -I"$fix/camera" "$fix/camera/test-mi8-camera-tpg.c" \
    -o "$run/test-mi8-camera-tpg"
ASAN_OPTIONS=detect_leaks=0 "$run/test-mi8-camera-tpg" >"$run/host-camera-tpg.log" 2>&1
python3 -B tools/tests/test-mi8-audio-apr.py >"$run/host-apr.log" 2>&1

# Compile/link probe only. Never package or boot a kernel before the UFS data
if [[ ${MI8_DWC3:-0} == 1 ]]; then
    for f in "$src"/bsd/dev/{mi8_usb.c,mi8_dwc3.c,hakios.dwc3.h,hakios.dwc3regs.h} "$src/iokit/Kernel/Mi8USBMux.cpp"; do
        [[ ! -e "$f" && ! -L "$f" ]] || exit 1
    done
    cp "$src/iokit/conf/files" "$run/iokit-files"
    touch "$run/usb-installed"
    python3 "$fix/usb/kernel.py" "$src" "$project/../res/hakios-alioth/devices/redmi-k40/overlays"
fi
# slice, init mount, and durability behavior are integrated.
if ! bash tools/build/build-kernel.sh --with-ath10k -j"${JOBS:-4}" >"$run/build.log" 2>&1; then
    grep -niE -A4 'error:|undefined symbol' "$run/build.log" | tail -35
    exit 1
fi
cp "$src/BUILD/obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837" "$run/kernel"
strings "$run/kernel" >"$run/strings"
for marker in 'PSCI SYSTEM_OFF returned' 'preserved volatile /dev' 'preserved read-only ufs_darwin root' '/dev/ufs_darwin_var' 'hostrpc continuous listener ready' 'mi8sns: stopped accel=' 'mi8cam: staged protocol 1' 'mi8cam: tpg protocol 1' 'mi8cam: raw protocol 1' 'mi8cam: raw stream protocol 1' 'mi8cam: camdev /dev/redwood-camera made'; do
    grep -Fq "$marker" "$run/strings"
done
grep -Fq 'WCD9340 chip ID' "$run/strings"
if [[ "${MI8_SHENG_UFS_COMPLETION:-0}" == 1 ]]; then
    grep -Fq 'dipper-sheng-ufs: slot' "$run/strings"
fi
if [[ "${MI8_GNSS_STAGE2:-0}" == 1 ]]; then
    grep -Fq 'mi8gnss: internal SPI loopback result=' "$run/strings"
fi
printf '%s\n' "$run"
printf 'APFS, shutdown and microphone checks passed.\n'
