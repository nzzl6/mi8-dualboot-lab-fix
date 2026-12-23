#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
project="$(cd "$here/.." && pwd)"
base="${DIPPER_PROJECT_ROOT:-$project/source/dipper-xnu}"
here="$project/source/fixes/storage"
mkdir -p "$base/work/runs"
k="$base/work/hackios"
out="$(mktemp -d "$base/work/runs/dipper-var-init.XXXXXXXX")"
printf 'Working directory: %s\n' "$out"
export PATH="$k/xnu-deps/host/bin:/usr/lib/llvm-21/bin:/usr/local/bin:/usr/bin:/bin"

cd "$k/userland"
python3 "$here/prepare-init.py" src/init.c "$out/init.c"
python3 "$project/source/fixes/apps/prepare-init-apps.py" "$out/init.c" "$out/init.c"
xnu-clang -arch arm64 -Os -static -nostdlib -ffreestanding -fno-stack-protector \
    -fno-builtin -Wall -Wextra -Ilibmini -Wl,-e,_start -Wl,-pagezero_size,0x100000000 \
    -o "$out/init" "$out/init.c" obj/mini.o obj/start.o

cp -L "$k/xnuloader/"*.h "$k/xnuloader/build.sh" "$out/"
python3 "$here/prepare-loader.py" "$k/xnuloader/loader.c" "$out/loader.c"
bash "$out/build.sh"
printf 'Linked init and the paired loader at %s\n' "$out"
