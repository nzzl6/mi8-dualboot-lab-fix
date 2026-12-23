#!/usr/bin/env bash
set -euo pipefail
out=${1:?run directory}
bin=$THEOS/toolchain/linux/iphone/bin
ref=../res/hakios-alioth/devices/redmi-k40/overlays/userland
python3 source/fixes/usb/mux.py "$ref/src/usbmux.c" "$out/usbmux.c"
"$bin/clang" -target arm64-apple-ios16.0 -isysroot "$THEOS/sdks/iPhoneOS16.5.sdk" \
    -O2 -Wall "$out/usbmux.c" -framework CoreFoundation -lMobileGestalt -o "$out/usbmux"
"$bin/ldid" -S "$out/usbmux"
sha256sum "$out/usbmux"
