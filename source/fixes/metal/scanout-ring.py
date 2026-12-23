"""Keep CPU composition off both live DPU buffers on dipper."""
from pathlib import Path
import sys

path = Path(sys.argv[1])
src = path.read_text()


def change(old, new, count=1):
    global src
    if src.count(old) != count:
        raise SystemExit(f"unexpected framebuffer source: {old!r}")
    src = src.replace(old, new)


def section(start, end, replacement):
    a = src.index(start)
    b = src.index(end, a)
    change(src[a:b], replacement)


# Use the same verified three-piece mapping as fb_native=1. Never register
# those pieces with IOSurface: the compositor needs exclusive write access.
change('0x9d400000ull, piece, kIODirectionInOut)', '0x9d400000ull, 3 * piece, kIODirectionInOut)')
section('			for (unsigned i = 0; i < 2; i++) {\n				uint32_t phys =',
        '				IOOptionBits wcRamOpts', '''			for (unsigned i = 0; i < sizeof(slots) / sizeof(slots[0]); i++) {
''')
change('				fBase = fFlipVirt[0];', '''				for (int i = 1; i < 3; ++i) {
					fFlipVirt[i] = gNativeBootVirt + i * piece;
					fFlipPhys[i] = fFlipPhys[0] + (uint32_t)(i * piece);
				}
				bzero(fFlipVirt[1], 2 * piece);
				fFlipLatched = 0;
				fFlipPending = -1;
				fFlipDraw = 1;
				fBase = fFlipVirt[fFlipDraw];''')
change('fallback %#x)', 'fallback ring=3 base %#x)')
# -1 denotes a direct IOSurface. Both latch paths run under gFlipStateLock.
change('fScanLatchedIsFallback = fScanPendingIsFallback;', '''fScanLatchedIsFallback = fScanPendingIsFallback;
		fFlipLatched = fFlipPending;
		fFlipPending = -1;''', 2)
change('fScanPendingIsFallback = (sCopy == NULL);', '''fScanPendingIsFallback = (sCopy == NULL);
	fFlipPending = sCopy == NULL ? fFlipDraw : -1;''')
change('sCopy != NULL ? sCopy->pixelPhys : fFlipPhys[0]', 'sCopy != NULL ? sCopy->pixelPhys : fFlipPhys[fFlipDraw]')
change('		sCopy = MiniIOSurfaceCopy(s->sid);', '''		sCopy = MiniIOSurfaceCopy(s->sid);
		if (sCopy == NULL) {
			return; // No composed frame exists for a failed direct retain.
		}''')
# Do not replace a queued fallback while the hardware may be latching it.
# Wait outside the lock; after a timeout preserve both owners and skip this flip.
change('	bool clearBootNow = false;\n','')
change('	if (s != NULL) {\n		sCopy = MiniIOSurfaceCopy', '''	for (unsigned ms = 0; ms < 20; ++ms) {
		IOLockLock(gFlipStateLock);
		bool busy = fScanPendingValid && fScanPendingIsFallback && (fDpuCtl[0x18 / 4] & 1);
		IOLockUnlock(gFlipStateLock);
		if (!busy) break;
		IOSleep(1);
	}
	if (s != NULL) {
		sCopy = MiniIOSurfaceCopy''')
change('		retiredPending = fScanPending;', '''		if (fScanPendingIsFallback) {
			IOLockUnlock(gFlipStateLock);
			if (sCopy != NULL) {
				MiniIOSurfaceEndDisplay(&sCopy, 1);
				MiniIOSurfaceDrop(sCopy);
			}
			return;
		}
		retiredPending = fScanPending;''')
section('	if (!fNativeADone && !fScanLatchedIsFallback', '	uint32_t zc =', '')
section('	if (clearBootNow) {', '	absolutetime_to_nanoseconds(mach_absolute_time() - t0', '')
section('			bool pendingFallback = fScanPendingValid', '		}\n		for (unsigned layer = 0; layer < SWAP_LAYERS;', '''			// A concurrent latch only promotes pending, so this slot stays free.
			fFlipDraw = (fFlipDraw + 1) % 3;
			while (fFlipDraw == fFlipLatched || fFlipDraw == fFlipPending)
				fFlipDraw = (fFlipDraw + 1) % 3;
			fBase = fFlipVirt[fFlipDraw];
			IOLockUnlock(gFlipStateLock);
			if (fFlipDraw == 0 && !fNativeADone) {
				bzero(fBase, fNativeBytes);
				fNativeADone = true;
			}
''')
path.write_text(src)
