#!/bin/bash
set -euo pipefail
project=$(cd "$(dirname "$0")/.." && pwd)
upstream=$project/local/hakios-metal
out=${MI8_METAL_BUILD_DIR:-$project/local/runs/hakios-metal-dipper}
dipper_root="${DIPPER_PROJECT_ROOT:-$HOME/dipper-xnu}"
export HAKIOS=${HAKIOS:-$dipper_root/work/hackios}
export THEOS=${THEOS:-$dipper_root/local/theos}
export PATH=/usr/lib/llvm-21/bin:/usr/local/bin:/usr/bin:/bin
test "$(git -c safe.directory="$upstream" -C "$upstream" rev-parse HEAD)" = d36f329e2684a1968b7c1a0ceee1661472cb707a
make_flags=(-j6)
if [[ -f "$out/include/hakios-metal/hakios_metal.h" ]] && grep -q provoking_vertex_mode "$out/include/hakios-metal/hakios_metal.h"; then
    make_flags+=(-B)
fi
mkdir -p "$out"
git -c safe.directory="$upstream" -C "$upstream" archive HEAD | tar -x -C "$out"
cd "$out"
sed -i 's/HakiosGPU/RedwoodGPU/g' src/iokit_transport.cpp
sed -i 's/0x06030500/0x06030001/g' include/hakios-metal/a6xx.hpp src/compiler.cpp
# Mesa 25.0.7 a6xx_gen1, GPUId(630). No LPAC register copies.
sed -i 's/kHasLpac = true/kHasLpac = false/;s/kInstrCacheSize = 127/kInstrCacheSize = 64/;s/kFibersPerSp = 128 \* 2 \* 16/kFibersPerSp = 128 * 16/' include/hakios-metal/a6xx.hpp
sed -i 's/kFibersPerSp = 128 \* 2 \* 16/kFibersPerSp = 128 * 16/' src/command.cpp
sed -i 's/if (o.hlsqCopies)/if (a6xx::kHasLpac \&\& o.hlsqCopies)/' src/compute.cpp
core=$project/local/hakios-core
test "$(git -c safe.directory="$core" -C "$core" rev-parse HEAD)" = 63fc2b4633bac3af8e57dadab9f5a8d4cb940438
mkdir -p air-mi8
cp "$core"/tools/mesa/air/*.[ch] "$core/tools/mesa/air/meson.build" air-mi8/
python3 "$project/source/fixes/metal/build-native-air.py"
sed -i 's|$(IOS_MESA_BUILD)/src/compiler/air/libair.a|$(CURDIR)/air-mi8/libair.a|g;s|$(IOS_MESA_SRC)/src/compiler/air|$(CURDIR)/air-mi8|g' tools/compiler.mk Makefile
python3 "$project/source/fixes/metal/msaa-stencil.py"
python3 "$project/source/fixes/metal/split-ib.py"
c++ -std=c++17 -O2 -Wall -Wextra -Werror -Iinclude \
    "$project/source/fixes/metal/test-ib-split.cpp" src/pm4.cpp -o out-test-ib-split
./out-test-ib-split >ib-split-test.log
python3 "$project/source/fixes/metal/native-plugin.py"
make "${make_flags[@]}" ios MESA=1 >build.log 2>&1
make -f Makefile -f "$project/source/fixes/metal/dipper.mk" MESA=1 dipper-plugin >plugin.log 2>&1
python3 "$project/source/fixes/metal/a630-tests.py"
make "${make_flags[@]}" test >test.log 2>&1
sha256sum "$project/source/fixes/metal/split-ib.py" \
    "$project/source/fixes/metal/split-ib.hpp" out/ios/libhakios-metal.a >ib-split-inputs.sha256
