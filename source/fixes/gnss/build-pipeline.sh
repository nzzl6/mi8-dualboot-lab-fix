#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
out=$(realpath -m "${1:?output directory required}")
sdk="$THEOS/sdks/iPhoneOS16.5.sdk"
bin="$THEOS/toolchain/linux/iphone/bin"
mkdir -p "$out"
aarch64-linux-gnu-gcc -static -O2 -Wall -Wextra -Werror guest-launch.c -o "$out/mi8-gnss-guest"
"$bin/clang" -target arm64-apple-ios16.0 -isysroot "$sdk" -Wall -Wextra -Werror -O2 \
    native-launch.c -lz -o "$out/mi8-gnss-launch"
"$bin/ldid" -S "$out/mi8-gnss-launch"
bash build.sh "$out/mi8-gnss"
file "$out/mi8-gnss-guest" "$out/mi8-gnss-launch" "$out/mi8-gnss"
"$bin/clang" -target arm64-apple-ios16.0 -isysroot "$sdk" -O2 -dynamiclib -fobjc-arc -fblocks -framework Foundation -lobjc -install_name /redwood/lib/libmi8-location-ui.dylib location_settings_ui.m -o "$out/location-ui.dylib"
"$bin/ldid" -S "$out/location-ui.dylib"
