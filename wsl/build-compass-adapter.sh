#!/usr/bin/env bash
# Rebuild the arm64 Compass process adapter from source/fixes/compass for the
# existing iOS 16.5/arm64 project. On WSL DrvFS signing may require root.
set -euo pipefail
project="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
out="${1:-$project/local/build/compass-fix}"
port="${DIPPER_PROJECT_ROOT:-$HOME/dipper-xnu}"
theos="${THEOS:-$port/local/theos}"
sdk="$theos/sdks/iPhoneOS16.5.sdk"
clang="${CLANG:-/usr/lib/llvm-21/bin/clang}"
ldid="${LDID:-$theos/toolchain/linux/iphone/bin/ldid}"
test -x "$clang"
test -x "$ldid"
test -d "$sdk"
mkdir -p "$out"
sources=("$project/source/fixes/compass/m8heading.m" "$project/source/fixes/compass/magnetic-declination.c")
if [[ ${MI8_LOCATION_TEST:-0} == 1 ]]; then
    sources+=("$project/source/fixes/gnss/network-observer.m")
fi
"$clang" -O2 -Wall -fobjc-arc -target arm64-apple-ios16.0 -isysroot "$sdk" \
  -dynamiclib -fuse-ld=lld \
  -framework Foundation -framework UIKit -framework CoreMotion -framework CoreLocation \
  -install_name /redwood/lib/m8heading.dylib \
  "${sources[@]}" -o "$out/m8heading.dylib"
"$ldid" -S -Cadhoc -Hsha256 "$out/m8heading.dylib"
sha256sum "$out/m8heading.dylib"
