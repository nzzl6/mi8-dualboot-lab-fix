set -eu
project="$(cd "$(dirname "$0")/.." && pwd)"
here="$project/source/fixes/radio"
cd "${DIPPER_PROJECT_ROOT:-$project/source/dipper-xnu}"
out="$(realpath -m "${1:?output directory}")"
base_root="$(realpath "${2:?prepared root directory}")"
mkdir -p "$out"
k=$PWD/work/hackios
export PATH="$k/xnu-deps/host/bin:/usr/lib/llvm-21/bin:/usr/local/bin:/usr/bin:/bin"
if ! test -e "$out/extract.log"; then
  7z x -o"$out/extract" "$k/ios165/rootfs.dmg" 'System/Library/Audio/Plug-Ins/HAL/BTAudioHALPlugin.driver/*' >"$out/extract.log"
fi
plugin="$out/extract/System/Library/Audio/Plug-Ins/HAL/BTAudioHALPlugin.driver"
test -s "$plugin/BTAudioHALPlugin"
test -s "$plugin/Info.plist"
test -d "$out/root" || cp -a "$base_root" "$out/root"
cp -a "$plugin" "$out/root/hal/"
chmod +x "$out/root/hal/BTAudioHALPlugin.driver/BTAudioHALPlugin"
xnu-clang -arch arm64 -isysroot "${THEOS:-$PWD/local/theos}/sdks/iPhoneOS16.5.sdk" -O1 -fobjc-arc -framework Foundation -framework SystemConfiguration -lobjc "$here/radio.m" -o "$out/root/bin/mi8_radio"
cp "$here/radio.plist" "$out/root/LaunchDaemons/com.redwood.radio.plist"
python3 "$k/tools/apfs/mkapfs.py" -z --plain fw -o "$out/root.apfs" "redwood=$out/root"
sha256sum "$out/root.apfs"
