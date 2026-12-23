#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
out=$1
sdk="$THEOS/sdks/iPhoneOS16.5.sdk"
bin="$THEOS/toolchain/linux/iphone/bin"
"$bin/clang" -target arm64-apple-ios16.0 -isysroot "$sdk" -Wall -Wextra -Werror -O2 \
    -fobjc-arc feed.m nmea.c -framework Foundation -framework CoreLocation -o "$out"
"$bin/ldid" -Sfeed.entitlements "$out"
