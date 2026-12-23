#!/usr/bin/env bash
# Build the Mi8 kernel with the framebuffer/layer fix used by native Metal experiments.
# Run inside Mi8Build WSL from the repository root.
set -euo pipefail
project="$(cd "$(dirname "$0")/.." && pwd)"
port_root="${DIPPER_PORT_ROOT:-${DIPPER_PROJECT_ROOT:-$HOME/dipper-xnu}}"
src_root="$port_root/work/hackios/xnu-src/xnu-8796.121.2"
framebuffer="$src_root/iokit/Kernel/MiniIOMobileFramebuffer.cpp"
bootargs="$src_root/pexpert/arm/pe_bootargs.c"
adreno="$src_root/bsd/dev/mi8_adreno.c"
gpu_client="$src_root/iokit/Kernel/RedwoodGPU.cpp"
run="$(mktemp -d "$project/local/runs/mi8-metal-kernel.XXXXXX")"

cp -p "$framebuffer" "$run/framebuffer.original"
cp -p "$bootargs" "$run/pe_bootargs.original"
cp -p "$adreno" "$run/mi8_adreno.original"
cp -p "$gpu_client" "$run/RedwoodGPU.original"
restore() {
    cp "$run/RedwoodGPU.original" "$gpu_client"
    cp "$run/mi8_adreno.original" "$adreno"
    cp "$run/framebuffer.original" "$framebuffer"
    cp "$run/pe_bootargs.original" "$bootargs"
}
trap restore EXIT

python3 "$project/source/fixes/metal/keep-layers.py" "$framebuffer"
python3 "$project/source/fixes/metal/scanout-ring.py" "$framebuffer"
python3 "$project/source/fixes/metal/bound-gpu-report.py" "$adreno"
python3 "$project/source/fixes/metal/retire-client-buffers.py" "$gpu_client"
# Match the explicit payload override. Keep the scan pool and layer fallback together.
mode=$(python3 "$project/tools/mi8_scanout.py")
grep -Fxq '	{ "fb_native", "2" },' "$bootargs" || { echo "unexpected fb_native default" >&2; exit 1; }
if [[ $mode == 1 ]]; then
    sed -i 's/{ "fb_native", "2" }/{ "fb_native", "1" }/' "$bootargs"
fi

export DIPPER_PROJECT_ROOT="$port_root"
export MI8_GNSS_STAGE2="${MI8_GNSS_STAGE2:-1}"
export MI8_LARGE_BOOT_LOG="${MI8_LARGE_BOOT_LOG:-1}"
export JOBS="${JOBS:-6}"
output="$(bash "$project/wsl/build-kernel-fix.sh" 2>&1 | tee "$run/build.log")"
kernel_run="$(printf '%s\n' "$output" | sed -n '\|^/.*/work/runs/dipper-var-kernel\.[^/]*$|p')"
test -x "$kernel_run/kernel"
cp "$kernel_run/kernel" "$run/kernel"
printf '%s\n' "$run"
