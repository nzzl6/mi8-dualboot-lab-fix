#!/usr/bin/env bash
set -euo pipefail
source_dir=$(realpath "${1:?ios-linuxkit source required}")
out=$(realpath -m "${2:?output directory required}")
here=$(cd "$(dirname "$0")" && pwd)
toolchain="${THEOS:?THEOS must identify the existing iOS toolchain}/toolchain/linux/iphone/bin"
sdk="$THEOS/sdks/iPhoneOS16.5.sdk"
test -x "$toolchain/clang"
test -f "$sdk/usr/include/sqlite3.h"
mkdir -p "$out"
python3 "$here/apply-linuxkit.py" "$source_dir"
cat > "$out/ios-cross.ini" <<EOF
[binaries]
c = ['$toolchain/clang', '-target', 'arm64-apple-ios16.0', '-isysroot', '$sdk']
ar = '$toolchain/llvm-ar'
strip = '$toolchain/llvm-strip'

[host_machine]
system = 'darwin'
cpu_family = 'aarch64'
cpu = 'arm64'
endian = 'little'

[properties]
needs_exe_wrapper = true
EOF
if [ ! -f "$out/build/build.ninja" ]; then
    meson setup "$out/build" "$source_dir" --cross-file "$out/ios-cross.ini" --buildtype=release -Dguest_arch=arm64
fi
ninja -C "$out/build" ish
cp "$out/build/ish" "$out/mi8-gnss-linuxkit"
"$toolchain/ldid" -S "$out/mi8-gnss-linuxkit"
file "$out/mi8-gnss-linuxkit"
