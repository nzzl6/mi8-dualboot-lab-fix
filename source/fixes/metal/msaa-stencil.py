"""Apply once to the pinned hakios-metal export before building either target."""
from pathlib import Path

def patch(path, edits):
    p = Path(path)
    s = p.read_text()
    for old, new in edits:
        assert s.count(old) == 1, old
        s = s.replace(old, new)
    p.write_text(s)

# Four S8 samples occupy four bytes per pixel. Align to 64 pixels and
# reserve 32 rows per group for the constant fill through the 8-bit blitter.
patch('src/texture.cpp', [
    ('multisample && (info->stencil ||', 'multisample && ((info->stencil && desc.samples != 4) ||'),
    ('a stencil plane is "\n                        "laid out apart and not for samples here', 'combined depth/stencil requires 4x'),
    ('uint64_t s8Pitch(uint32_t width)', '''uint64_t msStencilPitch(uint32_t w) { return ((uint64_t(w)+63)/64)*256; }
uint64_t msStencilBytes(uint32_t w, uint32_t h) { return msStencilPitch(w)*((uint64_t(h)+31)/32)*32; }
uint64_t s8Pitch(uint32_t width)'''),
    ('* pitch + 4095) / 4096 * 4096;\n    }\n    *infoOut', '''* pitch + 4095) / 4096 * 4096;
        if (info->stencil) bytes += msStencilBytes(desc.width, desc.height);
    }
    *infoOut'''),
    ('depthPlaneBytes() const { return', '''depthPlaneBytes() const {
    if (info_->depth && desc_.samples > 1) return pitch_ * ((uint64_t(desc_.height)+15)/16)*16;
    return'''),
    ('stencilPitch() const { return', '''stencilPitch() const {
    if (info_->stencil && desc_.samples == 4) return msStencilPitch(desc_.width);
    return'''),
    ('stencilPlaneBytes() const { return', '''stencilPlaneBytes() const {
    if (info_->stencil && desc_.samples == 4) return msStencilBytes(desc_.width, desc_.height);
    return'''),
])
patch('src/render.cpp', [('const uint32_t W = t.width(), H = t.height();\n    const uint32_t blit = rb2dBlitCntlClear(FMT6_8_UINT',
    '''const uint32_t W = t.samples() == 4 ? uint32_t(t.stencilPitch()) : t.width();
    const uint32_t H = t.samples() == 4 ? (t.height()+31)/32*32 : t.height();
    const uint32_t blit = rb2dBlitCntlClear(FMT6_8_UINT''')])
patch('tests/texture_test.cpp', [
    ('// a stencil plane is not served multisampled, nor a multisample depth that is stored into','// Check both planes including padding.'),
    ('CHECK(has(refusedMake(r, bad), "a multisample Depth32Float_Stencil8 texture"));','''auto ds = Texture::make(r.gpu, bad, &why);
    CHECK(ds != nullptr);
    if (ds) {
        CHECK_EQ(ds->stencilOffset(), 65536u);
        CHECK_EQ(ds->stencilPitch(), 512u);
        CHECK_EQ(ds->stencilPlaneBytes(), 16384u);
        CHECK_EQ(ds->buffer()->length(), 81920u);
    }
    bad.samples = 2;
    CHECK(has(refusedMake(r, bad), "a multisample Depth32Float_Stencil8 texture"));''')])
