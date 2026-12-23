#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 5 ]]; then
    echo "Usage: bash wsl/package-payload.sh KERNEL ROOT_APFS FLASHBOOT_APFS CMDLINE_FILE OUTPUT" >&2
    exit 2
fi
project="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
port="${DIPPER_PROJECT_ROOT:-$project/source/dipper-xnu}"
for input in "$1" "$2" "$3" "$4"; do test -s "$input"; done
test ! -e "$5"
args="$(cat "$4")"
# Daily dipper builds use the camera provider. Keep explicit diagnostic stages.
if ! grep -Eq '(^|[[:space:]])mi8_camera_stage=' <<< "$args"; then
    args="$args mi8_camera_stage=7"
fi
if grep -Eq '(^|[[:space:]])mi8_camera_stage=7([[:space:]]|$)' <<< "$args"; then
    for setting in mi8cam_dt=1 cam_skip_thumbnail_prepare=1; do
        key="${setting%%=*}"
        if ! grep -Eq "(^|[[:space:]])$key=" <<< "$args"; then
            args="$args $setting"
        fi
    done
fi
for flag in root_apfs=ufs_darwin var_store=0 var_apfs=1 ufs_write=1 mi8_psci_off=1 mi8_preserve_shutdown_mounts=1 audio=5 audio_seconds=0 mi8_av_duplex=1 bt_delay=5 mi8_ssc_compass_probe=1 mi8_slpi_start=1 mi8_slpi_rpc_probe=1; do
    key="${flag%%=*}"
    args="$(printf '%s\n' "$args" | awk -v key="$key" '{for(i=1;i<=NF;i++) if(index($i,key "=")!=1) printf "%s ",$i}') $flag"
done
python3 "$port/work/hackios/xnuloader/mkpayload.py" --usb -o "$5" "kernel=$1" "ramdisk=$2" "boot=$3" --cmdline "$args"
sha256sum "$5"
