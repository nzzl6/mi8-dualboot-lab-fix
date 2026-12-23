#!/usr/bin/env bash
# Link the Dipper Metal plugin against the existing pinned native build.
set -euo pipefail
project="$(cd "$(dirname "$0")/.." && pwd)"
run="$(realpath "${1:?supply the integration run directory}")"
dipper_root="${DIPPER_PROJECT_ROOT:-$HOME/dipper-xnu}"
export HAKIOS="${HAKIOS:-$dipper_root/work/hackios}"
export THEOS="${THEOS:-$dipper_root/local/theos}"
export PATH=/usr/lib/llvm-21/bin:/usr/local/bin:/usr/bin:/bin
build_dir="${MI8_METAL_BUILD_DIR:-$project/local/runs/hakios-metal-dipper}"
if [[ ! -f "$build_dir/ib-split-inputs.sha256" ]] ||
    ! (cd "$build_dir" && sha256sum -c ib-split-inputs.sha256); then
    MI8_METAL_BUILD_DIR="$build_dir" bash "$project/wsl/build-hakios-metal.sh"
fi
cd "$build_dir"
if grep -q provoking_vertex_mode include/hakios-metal/hakios_metal.h; then
    echo "Rebuild the native Metal artifacts with wsl/build-hakios-metal.sh before integration." >&2
    exit 1
fi
test -s out/ios/libhakios-metal.a
python3 "$project/source/fixes/metal/native-plugin.py" "$run/MetalDipper.m"
make -o out/ios/libhakios-metal.a -f Makefile -f "$project/source/fixes/metal/dipper.mk" MESA=1 \
    DIPPER_PLUGIN_DIR="$run" DIPPER_PLUGIN_SOURCE="$run/MetalDipper.m" dipper-plugin
