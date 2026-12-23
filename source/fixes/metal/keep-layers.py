"""Mi8 framebuffer fixes ported from hakios-alioth.

1. Layers a swap does not name are kept (alioth 62c861f3).
2. Higher swap layers are blended source-over on the processor copy road
   (alioth's pixel_over; otherwise a transparent CA frame overwrote the map).
"""
from pathlib import Path
import sys

target = Path(sys.argv[1])
source = target.read_text()

def replace(old, new):
    global source
    assert source.count(old) == 1, old
    source = source.replace(old, new)

# --- state kept by the framebuffer itself, not one connection --------------
replace('uint8_t         fSwap[SWAP_QUEUE][SWAP_SIZE];   /* the swaps on their way to the panel (fb_queue), from fSwapFirst on */',
        '''uint8_t         fSwap[SWAP_QUEUE][SWAP_SIZE];   /* the swaps on their way to the panel (fb_queue), from fSwapFirst on */
\tuint8_t         fLastSwap[SWAP_SIZE];           /* the last swap with omitted layers filled in */''')
replace('fSwapLock = IOLockAlloc();', '''fSwapLock = IOLockAlloc();
\tbzero(fLastSwap, sizeof(fLastSwap));''')

# --- present(): keep layers omitted by a frame-only swap (alioth 62c861f3) ---
replace('''\tmemcpy(fSwap[slot], swap, SWAP_SIZE);
\tfor (unsigned layer = 0; layer < SWAP_LAYERS; layer++) {
\t\tuint32_t sid = swapWord(swap, SWAP_SURFACE(layer));''', '''\tmemcpy(fSwap[slot], swap, SWAP_SIZE);
\t{
\t\t/* Only the layers in SWAP_LAYERS_SET change; those in SWAP_LAYERS_CLEARED go; the rest keep the previous swap. */
\t\tuint8_t * now = fSwap[slot];
\t\tuint32_t set = swapWord(swap, SWAP_LAYERS_SET), cleared = swapWord(swap, SWAP_LAYERS_CLEARED), kept = 0;

\t\tfor (unsigned layer = 0; layer < SWAP_LAYERS; layer++) {
\t\t\tuint32_t bit = 1u << layer;

\t\t\tif ((set & bit) || (cleared & bit) || swapWord(fLastSwap, SWAP_SURFACE(layer)) == 0) {
\t\t\t\tcontinue;
\t\t\t}
\t\t\tmemcpy(now + SWAP_SURFACE(layer), fLastSwap + SWAP_SURFACE(layer), 4);
\t\t\tmemcpy(now + SWAP_SOURCE(layer), fLastSwap + SWAP_SOURCE(layer), 16);
\t\t\tmemcpy(now + SWAP_ENABLED(layer), fLastSwap + SWAP_ENABLED(layer), 4);
\t\t\tmemcpy(now + SWAP_DEST(layer), fLastSwap + SWAP_DEST(layer), 16);
\t\t\tkept |= bit;
\t\t}
\t\tif (kept != 0) {
\t\t\tset |= kept;
\t\t\tmemcpy(now + SWAP_LAYERS_SET, &set, 4);
\t\t}
\t\tmemcpy(fLastSwap, now, SWAP_SIZE);
\t}
\tfor (unsigned layer = 0; layer < SWAP_LAYERS; layer++) {
\t\tuint32_t sid = swapWord(fSwap[slot], SWAP_SURFACE(layer));''')

# --- premultiplied source-over for layers above the base ----------------
replace('''\treturn rb | ga;
}

/*
 * Where the middle of the `i`th''', '''\treturn rb | ga;
}

/* Premultiplied source-over: the higher layer's pixels over the lower ones (alioth's pixel_over). */
static inline uint32_t
pixel_over(uint32_t s, uint32_t d)
{
\tuint32_t ia = 255 - (s >> 24), rb, ag;

\tif (ia == 0) {
\t\treturn s;
\t}
\tif (ia == 255) {
\t\treturn d;
\t}
\trb = (d & 0x00ff00ff) * ia;
\tag = ((d >> 8) & 0x00ff00ff) * ia;
\trb = ((rb + 0x00800080 + ((rb >> 8) & 0x00ff00ff)) >> 8) & 0x00ff00ff;
\tag = (ag + 0x00800080 + ((ag >> 8) & 0x00ff00ff)) & 0xff00ff00;
\treturn s + (rb | ag);
}

/*
 * Where the middle of the `i`th''')

replace('\tbool            filter, unscaled, copyOnly;', '\tbool            filter, unscaled, copyOnly, over;')

# --- drawLayer/drawRows: blend later layers over what is already in fBase ---
replace('\tvoid drawLayer(MiniIOSurface * s, const int32_t * src, const int32_t * dst);',
        '\tvoid drawLayer(MiniIOSurface * s, const int32_t * src, const int32_t * dst, bool over);')
replace('IOMobileFramebuffer::drawLayer(MiniIOSurface * s, const int32_t * src, const int32_t * dst)\n{',
        'IOMobileFramebuffer::drawLayer(MiniIOSurface * s, const int32_t * src, const int32_t * dst, bool over)\n{')
replace('\tjob.filter = filter;\n\tjob.unscaled =', '\tjob.filter = filter;\n\tjob.over = over;\n\tjob.unscaled =')

replace('''\t\tif (job->unscaled) {
\t\t\t/* not scaled at all */
\t\t\tmemcpy(to + px0, pixels + (size_t) (sy + y - py0) * stride + (size_t) sx * 4, (size_t) sw * 4);
\t\t\tcontinue;
\t\t}''', '''\t\tif (job->unscaled) {
\t\t\t/* not scaled at all */
\t\t\tconst uint32_t * row = (const uint32_t *) (pixels + (size_t) (sy + y - py0) * stride) + sx - px0;

\t\t\tif (!job->over) {
\t\t\t\tmemcpy(to + px0, row + px0, (size_t) sw * 4);
\t\t\t\tcontinue;
\t\t\t}
\t\t\tfor (int32_t x = cx0; x < cx1; x++) {
\t\t\t\tto[x] = pixel_over(row[x], to[x]);
\t\t\t}
\t\t\tcontinue;
\t\t}''')

replace('''\t\tmemcpy(to + cx0, line + cx0, (size_t) (cx1 - cx0) * 4);
\t\tif (gProbe) {''', '''\t\tif (job->over) {
\t\t\tfor (int32_t x = cx0; x < cx1; x++) {
\t\t\t\tto[x] = pixel_over(line[x], to[x]);
\t\t\t}
\t\t} else {
\t\t\tmemcpy(to + cx0, line + cx0, (size_t) (cx1 - cx0) * 4);
\t\t}
\t\tif (gProbe) {''')

# --- fallback composition: first drawn layer overwrites, later ones blend ---
replace('''\tbool blanked = false;
\tbool report;

\tbool complete = true;''', '''\tbool blanked = false;
\tbool composited = false;
\tbool report;

\tbool complete = true;''')
replace('''\t\t\t\t\t} else {
\t\t\t\t\t\tdrawLayer(s, src, dst);
\t\t\t\t\t}
\t\t\t\t\tfDamageUse = false;''', '''\t\t\t\t\t} else {
\t\t\t\t\t\tdrawLayer(s, src, dst, composited);
\t\t\t\t\t\tcomposited = true;
\t\t\t\t\t}
\t\t\t\t\tfDamageUse = false;''')
replace('''\t\t\t\t\t\t\tdrawLayer(s, src, dst);
\t\t\t\t\t\t}
\t\t\t\t\t} else {''', '''\t\t\t\t\t\t\tdrawLayer(s, src, dst, composited);
\t\t\t\t\t\t\tcomposited = true;
\t\t\t\t\t\t}
\t\t\t\t\t} else {''')

# --- one road for an application's drawables (alioth 29fc2895), adapted to
# The independent fallback ring protects scanout. Resume direct presentation
# immediately when the next swap satisfies the driver's single-layer checks.
target.write_text(source)
