#!/usr/bin/env bash
# Adapt the existing Mi8Build baseline temporarily; preserve its current files.
set -euo pipefail
project="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
port="${DIPPER_PROJECT_ROOT:-$HOME/dipper-xnu}"
cd "$port"
mkdir -p work/runs
exec 8>work/runs/wifi-test.lock
flock -n 8
run="$(mktemp -d "$PWD/work/runs/lab-fix-radio.XXXXXXXX")"
lx=work/hackios/wifi/lx/src/lx_80211.c
sta=work/hackios/xnu-src/xnu-8796.121.2/bsd/dev/redwood_sta.c
apple="$(dirname "$sta")/redwood_apple80211.c"
wifi="$(dirname "$sta")/redwood_wifi.c"
obj=work/hackios/xnu-deps/build/ath10k/out/ath10k.o
wpa="$(dirname "$lx")"
cp -p "$apple" "$lx" "$sta" "$obj" "$wifi" "$wpa/lx_wpa.c" "$wpa/lx_wpa.h" "$run/"
restore() {
  cp -p "$run/redwood_apple80211.c" "$apple"
  cp -p "$run/redwood_wifi.c" "$wifi"
  cp -p "$run/lx_80211.c" "$lx"
  cp -p "$run/redwood_sta.c" "$sta"
  cp -p "$run/ath10k.o" "$obj"
  cp -p "$run/lx_wpa.c" "$run/lx_wpa.h" "$wpa/"
  touch "$lx" "$wpa/lx_wpa.c"
}
trap restore EXIT
python3 "$project/source/fixes/radio/overlay.py" work/hackios
if [[ ${MI8_TKIP:-0} == 1 ]]; then
  for patch in tkip.py pure-tkip.py tkip-cap.py; do
    python3 "$project/source/fixes/radio/tkip/$patch" work/hackios
  done
  if [[ ${MI8_WEP:-0} == 1 ]]; then python3 "$project/source/fixes/radio/wep.py" work/hackios; fi
fi
if [[ ${MI8_NETWORK_LOCATION:-0} == 1 ]]; then python3 "$project/source/fixes/radio/location-scan.py" "$apple"; fi
python3 - "$wifi" <<'PY'
from pathlib import Path
import sys
path = Path(sys.argv[1])
source = path.read_text()
old = '\t\treturn quiet;'
new = '\t\tif (PE_parse_boot_argn(name, &value, sizeof(value))) return value;\n' + old
assert source.count(old) == 1
path.write_text(source.replace(old, new))
PY
export DIPPER_PROJECT_ROOT="$port"
if [[ ${MI8_NATIVE_METAL:-0} == 1 ]]; then
  metal_run="$(bash "$project/wsl/build-mi8-metal-kernel.sh")"
  cat "$metal_run/build.log"
else
  bash "$project/wsl/build-kernel-fix.sh"
fi
