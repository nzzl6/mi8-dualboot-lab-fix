"""Run the generated slot selector against every latch/pending combination."""
from pathlib import Path
import subprocess
import sys
import tempfile

src = Path(sys.argv[1]).read_text()
start = src.index('fFlipDraw = (fFlipDraw + 1) % 3;')
selector = src[start:src.index('fBase = fFlipVirt[fFlipDraw];', start)]
assert src.count('fFlipLatched = fFlipPending;') == 3
assert src.count('fFlipPending = sCopy == NULL ? fFlipDraw : -1;') == 1
assert 'sCopy->pixelPhys : fFlipPhys[fFlipDraw]' in src
assert 'slots[slotCount].phys = phys;' not in src
assert 'if (clearBootNow)' not in src
test = '''
#include <cassert>
int main() {
    for (int fFlipLatched = -1; fFlipLatched < 3; ++fFlipLatched)
    for (int fFlipPending = -1; fFlipPending < 3; ++fFlipPending)
    for (int prior = 0; prior < 3; ++prior) {
        int fFlipDraw = prior;
        SELECTOR
        assert(fFlipDraw >= 0 && fFlipDraw < 3);
        assert(fFlipDraw != fFlipLatched && fFlipDraw != fFlipPending);
    }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / 'ring'
    subprocess.run(['c++', '-Wall', '-Werror', '-x', 'c++', '-', '-o', binary],
                   input=test.replace('SELECTOR', selector), text=True, check=True)
    subprocess.run([binary], check=True, timeout=5)
print('PASS: 48 scanout ring states')
