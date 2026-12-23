#!/usr/bin/env bash
# Mi8Build WSL with the local dipper workspace. Build only, no device access.
set -euo pipefail
cd "$(dirname "$0")/.."
id=${1:?supply a new run id}
[[ $id =~ ^[a-zA-Z0-9][a-zA-Z0-9_-]+$ ]]
run="$PWD/local/runs/$id"
mkdir "$run"
export DIPPER_PROJECT_ROOT="${DIPPER_PROJECT_ROOT:-$HOME/dipper-xnu}"
export THEOS="${THEOS:-$DIPPER_PROJECT_ROOT/local/theos}"
if [[ ${MI8_USB_PROBE:-0} == 1 ]]; then
    [[ ${MI8_USB_MODE:-0} == 0 ]] || exit 2
    export MI8_DWC3=1
fi
case ${MI8_USB_MODE:-0} in
    0) ;;
    3) export MI8_DWC3=1 ;;
    *) exit 2 ;;
esac
if [[ ${MI8_USB_MODE:-0} == 3 ]]; then
    bash wsl/build-mi8-usbmux.sh "$run" >"$run/mux.log" 2>&1
fi
export MI8_NETWORK_LOCATION=${MI8_NETWORK_LOCATION:-1}
if [[ ${MI8_METAL_PROBE:-0} == 1 ]]; then
    export MI8_NATIVE_METAL=${MI8_NATIVE_METAL:-0}
else
    export MI8_NATIVE_METAL=${MI8_NATIVE_METAL:-1}
fi
bash wsl/test-mi8-integration.sh "$run" >"$run/host.log" 2>&1
MI8_TKIP="${MI8_TKIP:-1}" MI8_SHENG_UFS_COMPLETION=1 MI8_LARGE_BOOT_LOG=1 MI8_GNSS_STAGE2=1 bash wsl/build-existing-wsl.sh >"$run/kernel-build.log" 2>&1
bash wsl/build-compass-adapter.sh "$run" >"$run/compass.log" 2>&1
MI8_CAMERA_RUN="$id" bash local/scripts/run_camera_af_provider_build.sh >"$run/camera.log" 2>&1
bash source/fixes/gnss/build-pipeline.sh "$run/pipeline" >"$run/gnss.log" 2>&1
# Opt in only for two consecutive boots of this exact payload.
if [[ ${MI8_APFS_TEST:-0} == 1 ]]; then
    bin=$THEOS/toolchain/linux/iphone/bin
    $bin/clang -target arm64-apple-ios16.0 -isysroot $THEOS/sdks/iPhoneOS16.5.sdk -O2 -Wall -Werror source/fixes/storage/verify-apfs-boot.c -o $run/verify-apfs-boot
    $bin/ldid -S $run/verify-apfs-boot
fi
if [[ ${MI8_NATIVE_METAL:-0} == 1 ]]; then
    bash wsl/build-mi8-native-plugin.sh "$run" >"$run/native-metal.log" 2>&1
fi
if [[ ${MI8_WEBGL_PROBE:-0} == 1 ]]; then
    bin=$THEOS/toolchain/linux/iphone/bin
    "$bin/clang" -target arm64-apple-ios16.0 -isysroot "$THEOS/sdks/iPhoneOS16.5.sdk" -O2 -Wall -Werror source/fixes/webgl/localhost.c -o "$run/webgl-probe"
    "$bin/ldid" -S "$run/webgl-probe"
    version_dir=local/runs/20261220-gnss-spi3/gps36
    echo "a3571e27bf37b91cefd96f07b01f60984acb62cb716aa4ca5fc72d88f0134267  $version_dir/metal-version.h" | sha256sum -c -
    "$bin/clang" -target arm64-apple-ios16.0 -isysroot "$THEOS/sdks/iPhoneOS16.5.sdk" \
        -O2 -Wall -dynamiclib -I"$version_dir" -framework Foundation -framework Metal \
        -install_name /redwood/lib/mi8-webgl.dylib source/fixes/webgl/device.m -o "$run/mi8-webgl.dylib"
    "$bin/ldid" -S "$run/mi8-webgl.dylib"
fi
python3 tools/package-mi8-integration.py "$run"
