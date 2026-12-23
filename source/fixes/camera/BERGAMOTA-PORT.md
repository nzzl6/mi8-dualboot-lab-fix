# Bergamota-fix camera port plan (iOS 16.5, Mi 8 dipper)

Reference is the local Bergamota-fix snapshot. Its working driver was reconstructed
from patches 3075..3092 into
`local/reference-bergamota-camera-src/bsd/dev/dipper_camera.c` (3789 lines,
SHA-256 d321f98a7b4f026e6a0931d1225456771f4ad1e16c22de4ed52fead3948b3674).
It is research input, not compiled into this tree and not a generic ROM.

## Already proven on this iOS 16.5 tree (RAM diagnostics)

- Mi 8 GPIO75 is TLMM EAST, not NORTH; the correction eliminates the EEPROM reset.
- The complete main-sensor power path reaches the IMX363 (address 0x1a, ID 0x0363)
  and EEPROM 0x50 (64-byte FNV-1a fingerprint 0x35da2790). The probe restores
  clocks/supplies with result 0 and no captured panic.
- This validates the Mi 8 hardware tables and power plan used by Bergamota's
  `s0_up`/`c2` code. The current `mi8_camera_probe.c.inc` remains only a staged
  identifier; do not represent it as a camera driver.

## Why the reference cannot be dropped in

- Reference file is compiled under the iOS 26 tree's `ARM64_BOARD_CONFIG_SWEET`,
  has its own sysctl interface (`kern.sweet_cam*`), and depends on Sweet kernel
  services absent here: `sweet_smmu_map_sid/map32/map32_pages/bank_fault`,
  `sweet_rpmh_vreg_set/arc_vote`, `sweet_spmi_read/write`, `sweet_dma_sync_va`,
  `sweet_board_is`. The current tree has different rename/ABI and memory layout.
- The current root's `libredwood-media.dylib` already has an older camera provider
  which opens `/dev/redwood-camera` and consumes RWFRAME1 frames. HakiOS upstream
  uses the same model under `/dev/hakios-camera` (local/reference-hakios). Choose
  one provider contract; do not expose two incompatible frame paths.

## Port slices in order

1. Adapt the reference's proven `s0_up/s0_down`, `i2c_read16`, clock and pin code
   to the current accepted probe and extend its restore checks; validate TPG.
2. Back the reference's SMMU/DMA dependency with the current tree's SMMU/memory
   helpers: map the write-master buffer, cache-flush, and poll frame-done. Port
   CSID0/IFE0 TPG first (reference `cam_c3`, 640x480 RAW8, four frame slots).
   Host-test bounds and restore; RAM-test before any persistent write.
   The self-contained first target is lines 802..1123 of the reconstructed
   reference (`static void cam_c3(void)`): it ends immediately before the
   3077 sensor-path section. It calls `sweet_smmu_map_sid` for the IFE stream
   IDs, `sweet_smmu_map32` for the 32-bit write-master window,
   `sweet_smmu_bank_fault` for fault polling, `sweet_dma_sync_va` around the
   buffer, and the reference's clock/reset helpers already analysed above.
   Start by supplying thin adapters for those four calls and compile this slice
   alone; do not pull the later userspace-controlled streaming code into the
   first test.
3. Port sensor mode/sequence and CSIPHY0/CSID0/IFE0 (reference `cam_c4` and later
   `cam_prof` tables), verifying raw frame contents, frame count, 30 fps exposure
   and teardown. Do not copy the known HakiOS review bugs (read/free race,
   unprivileged mode control).
4. Expose a bounded `/dev/redwood-camera` compatibility layer for the existing
   `libredwood-media.dylib` provider, or build and inject a matched provider.
   Confirm Camera app preview first, then JPEG save, then front/tele; maintain
   existing compass and shutdown/APFS behavior. Keep fastboot RAM fallback and
   old boot partition backup until the whole path is accepted.

## 2026-12-19 implementation state

The first self-contained slice is now implemented as the separate,
dormant-by-default `mi8_camera_stage=4` diagnostic (files
`mi8_camera_tpg.c.inc` and `test-mi8-camera-tpg.c`; folded into
`bsd/dev/mi8_rproc.c` by `apply.py`).  It uses this tree's existing apps-SMMU
lock and page-table attribute scheme, but gives the camera its own context
bank and six exact-SMR routes.  The 1.2 MiB buffer is mapped page-by-page into
a 32-bit IOVA window; no 2 MiB alias of unrelated kernel memory is exposed.
The bring-up is deliberately stricter than the reference: an invalid SMMU
precondition or a failed readback never proceeds to CSID/IFE, and the aligned
16 KiB MMIO mappings are kept separately from their register offsets so
`ml_io_unmap` does not hit the pmap alignment panic found in the first RAM
candidate.

The host model passes 18 scenarios (success with sticky CBAR and/or sticky
S2CR-FAULT restore, five
write-before-hardware refusals, partial-route/register rollback, clock/branch
timeouts, block reset timeouts, late/missing WM0 update ack, bounded frame
timeout, SMMU fault and TLB timeout).  It is only a software model.

The v2 kernel produced the same 640x480 RAW8 frame in three RAM runs: a warm
same-loader run (bank 40, kernel time 682.06 s), a first cold-boot run
(bank 42, kernel time 55.096 s), and a second cold-boot run with a longer
settle time (bank 42, kernel time 83.462 s).  The clean-return cold run:

- VFE0 hardware version `0x10010000`, CSID0 `0x1`, both resets acknowledged;
- WM0 `BUF_DONE` after 45.4 ms (the first cold run measured 45.8 ms),
  CSID RDI0 status `0x1ff8`;
- SMMU context FSR `0x400` only (the AArch64 format field), global GFSR `0`,
  no translation fault;
- slot 0 changed from `0xa5` in all 307,200 bytes (FNV-1a `0x2cc819c5`);
  slots 1..3 remained untouched (FNV-1a `0x1ac50dc5`);
- sampled rows show the reference 80-pixel colour-bar pattern with only
  `0x00`/`0xff` values (for example row 0 columns 1/16..15/16:
  `ff ff 00 00 ff ff 00 00`);
- `clock restore=yes`; routes were revoked and `SCTLR.M=0` (`routes_inert=yes`).
  The hypervisor refused the CBAR restore (wrote 0, read `0x1f300` on bank
  42) and refused restoring the six formerly-FAULT S2CRs from translate
  (`0x2a`) back to `0x200ff`, so `exact_restore=no`.  SMRs were invalidated
  first, so the old S2CR values remain inert and unusable until reboot.  The
  buffer and tables were freed.

The buffer wrote the same FNV-1a `0x2cc819c5` in every run.  The warm run
then stayed alive about 80 s and returned cleanly on `oem stop`
(`returned 1348782 0`).  An initial cold run stopped only 5 s after stage 4
was too early for the freshly booted system to hand back; the loader
classified it as `hung 774640 0` even though TPG had finished.  The
repeat cold run waited about 90 s after stage 4 and returned cleanly
(`returned 1386251 0`) with no panic.  The shutdown log still records an
independent mi8gpu SMMU sticky-CBAR restore mismatch, but it no longer
prevents the loader return.  No partition was written; the accepted compass
image remains the persistent boot image.

## iDroid camera reference (reviewed 2026-12-19)

Reference: a local sibling `res/iDroid` checkout, clean `main` at
`3ed288c650a8ff83d092428748ea0f8612c355c2` (GPL-3.0-or-later;
iOS 27.2.1 / iPhone14,7 on an Android host).  It is an architectural
reference, not a drop-in for this iOS 16.5 tree or for the Mi 8:

- `guest/camera/provider.m` implements the `ISP.mediacapture` provider for
  `FigCaptureDevice`/`FigCaptureStream`.  It advertises separate
  `PrimaryScaler` and `StillImage` outputs.  Setting
  `StillImageCaptureNow` sends a shutter command over the control descriptor;
  the producer then returns a still tagged separately from preview.  Both
  outputs receive NV12 `CVPixelBuffer`s.  There is no JPEG encoder here:
  Camera.app's normal still pipeline receives the full-resolution image.
- `scripts/build-camera.sh` builds a standalone arm64e
  `/System/Library/MediaCapture/ISP.mediacapture`; it does not replace XNU's
  raw sensor path.  `tools/fwprep/camera.go` rewrites the capture profile to
  describe the provider's outputs and lenses, and reduces Apple-ISP effects
  and memory pools (8/24/4 MB initial categories).  The device/profile,
  private class layouts and build target there are D27/iOS 27.2.1; those
  pieces cannot be assumed valid for the Mi 8's iOS 16.5 capture graph.
- Its producer is Android Camera2: `app/src/dev/idroid/panel/CameraLink.java`
  gets processed `YUV_420_888` frames at chosen preview/still sizes, packs
  NV12 and writes them over the local socket.  It is therefore **not an ISP
  or IMX363 driver**.  For Mi 8 the producer must be our own userspace camera
  daemon reading the kernel RAW ring and running the software ISP.

Portable architecture for Mi 8: kernel `/dev/redwood-camera` RAW ring and
controls -> one userspace camera daemon (AE/AWB/demosaic/resize, NV12 output,
preview/still routing) -> a single FigCapture-compatible provider in
`cameracaptured`.  The HakiOS `camera_device.c` is the closer reference for
the iOS 16.5 provider boundary; iDroid is the clearer reference for keeping
the provider and hardware producer separate.  Do not expose two provider
contracts and do not try to reuse Android's Camera2/YUV service on dipper.
For a 6 GB Mi 8 the minimal first provider should expose only the rear main
lens and one preview format, omit unsupported Apple effects/multi-camera
features, bound buffer pools, and deliver a full-resolution `StillImage`
separately.  GPL source/code from iDroid may be reused only with compatible
licensing and notices; the clean-room alternative is to implement the
observed provider contract independently.

## 2026-12-19 stage 5: IMX363 mode 2 RAW10 in RAM

`mi8_camera_stage=5` now performs one bounded real-sensor capture.  It reuses
the TPG's apps-SMMU bank/route selection and generalized multi-L3 page tables
(two L3 tables for the 2.85 MiB frame plus guard), but replaces the CSID TPG
with CSIPHY0 four-lane D-PHY input and the real IMX363.  The local private
Android sequence (100 records, init + mode 2) is embedded at build time by
`apply.py`; it is not copied into the public source tree.  The driver programs
PLL2 960 MHz / PLL3 384 MHz, the five CSI/IFE RCGs and nine branches, CSIPHY0
lanes, VFE0/CSID0 RAW10 (DT `0x2b`), IFE0 write master 0, then powers the
sensor through the proven TLMM/PMIC/L22 path, writes mode 2, forces frame
length `2460` (`0x099c`), records default exposure `0x04be`, and starts one
shot.  It does not implement auto exposure, autofocus, continuous streaming or
a userspace provider.

The clean cold-boot RAM run (v3 kernel, after the phone re-entered normal
fastboot) produced:

- PLL2/PLL3 locked, CSIPHY0 version `0x10000000`, IMX363 ID `0x0363`, 100
  sequence records with 0 NACKs, readback `0x0112=0x0a`, `0x0114=0x03`,
  frame length `0x099c`, exposure `0x04be`;
- `WM0 BUF_DONE` about 34 ms after stream-on; SMMU context FSR `0x400` only
  (format field), global GFSR 0, no translation fault;
- CSID RX status `0x4003ff`, RDI0 `0x1ff8`; VFE bus status `0x4/0x1/0`;
- **2,591,986 of 2,592,000 frame bytes changed** from the `0xa5` fill, guard
  bytes changed 0, FNV-1a `0xab456ea7`; row byte means `26 24 24 25 21`;
- `raw result=0 frame_done=1`, `stage=5 end result=0`; clock restore returned
  to the quiescent state and SMMU routes were inert (CBAR sticky again).
  The process exited the loader cleanly as `returned 1391060 0`.

An earlier cold-boot v2 run also captured the frame (2,591,993 changed bytes,
FNV-1a `0x5baee2c7`, different sensor values); it reported `frame_done=0`
only because the statistics scan cleared that bookkeeping field after the
successful capture.  v3 fixed that field and reproduced the capture.  The
first run, before the sequence path was corrected, reached sensor ID and wrote
no sequence; its safe gate returned `stage=5 end result=5` after restoring
everything, with no panic.  See `local/runs/20261219-camera-raw/report.json`.

### Stage 6: three-buffer continuous RAW10

`mi8_camera_stage=6` extends the same hardware path to a 60-frame continuous
run.  It allocates three 2.87 MiB slots, maps all of them through a five-L3
SMMU window, and after each WM0 done advances the write-master address to the
next slot before clearing the done status.  The cold-boot RAM result was:

- **60/60 frames**, every slot delivered: changed bytes 2,588,365 / 2,588,256
  / 2,588,294 (guard changed 0 in all three), distinct FNV-1a values
  `0x92e6e49d`, `0x7b9519c5`, `0xd5ccf8eb`; row statistics are distinct;
- first-to-last 59 intervals: min 32,660 us, max 33,915 us, total
  1,963,358 us (about 30 fps average);
- SMMU context FSR `0x400` only, GFSR 0; CSID RX `0x4003ff`, RDI0 `0x1ff8`;
- `raw stream result=0 frames=60/60 frame_done=1 slots=1/1/1`; clocks went
  back to quiescent and SMMU routes were inert; loader returned `1219670 0`
  with no panic.

This is a fixed-length kernel diagnostic loop, not yet a persistent camera
device.  It has no AE/AWB/autofocus loop, no kernel read/command ABI and no
userspace provider.  The current root's `libredwood-media.dylib` was
inspected: it contains `isp_*`, FigCapture `RedwoodCaptureDevice` and
`/dev/redwood-camera` strings, but it is the POCO X5 Pro provider (sensor
tables/tuning and format assumptions are not Mi 8's).  HakiOS's pinned
userland source (`camera_isp.c/h`, `camera_device.c`) was fetched locally for
inspection.  Its `inject_media.c + camera_device.c + camera_isp.c` has now
been compiled with the current iPhoneOS 16.5 SDK into an arm64 dylib
(`local/camera-provider/build/libhakios.media.dylib`,
SHA-256 `28f022d35fdc83db0aa267864780fb5080051f419e2b7764d6b383dab2699d57`),
with `isp_init/measure/render_nv12/render_still_nv12` present.  That artifact
is still the unmodified HakiOS/POCO provider (`/dev/hakios-camera`); it has
not been injected or run.  It still needs Mi 8 camera descriptors, a Mi 8
node/format adaptation, a kernel device/ring ABI, and root injection before
Camera.app.

### Stage 7: first userspace RWFRAME1 endpoint and real ISP consumption

`mi8_camera_stage=7` creates `/dev/redwood-camera` early and keeps the stage 6
three-slot session alive on demand.  `open` starts a kernel thread, `read`
returns an `RWFRAME1` header plus a snapshot of the latest completed RAW10
slot, and the last `close` stops the session and restores the hardware.
Cold-boot RAM run 05 proved node creation and showed that the current root's
existing `libredwood-media.dylib` opens the node and requests its front stream
(sensor 2).  Run 06 made the header echo the requested sensor number while
the hardware stays on the verified IMX363 mode 2 path.  The provider then
logged `frames of 1920x1080 from the kernel (the Front Camera)`, ran the
software ISP AE/AWB (`frame 1 ... exposure 16.4 ms, gain 1.0x ... lux index
150`), and stopped its stream with **95 frames, 0 pictures given**.  The
session itself delivered 146 completed hardware frames before shutdown.

This is genuine end-to-end frame consumption by the existing userspace
software ISP/provider through the new kernel endpoint.  It is not yet a
validated Camera.app result: no photograph was delivered (`0 pictures
given`), the provider switched from back to front because the old dylib
advertises two streams, sensor identity is only echoed for compatibility,
write commands do not yet drive exposure/focus/switch, and no visual preview
was confirmed.  The adapted HakiOS single-back-camera provider candidate is
built but not injected; it needs this cdev's write contract completed before
a proper Mi 8 provider test.

### Stage 7 v2 adapted provider: NV12 preview buffers delivered

An independent root APFS (`local/build/root-mi8cam-v2.apfs`) replaced the
existing two-stream dylib with the adapted single-back-camera
`libredwood-media-mi8.dylib`.  Its advertised formats were corrected to the
iPhone-X-compatible 4032x3024@30 / 4224x2376@60 descriptions required for
FigCapture graph matching; actual kernel frames remain mode-2 1920x1080 and
the software ISP scales them.

The cold RAM run logged one `IMX363 back camera` stream, the graph starting
it, `frames of 1920x1080 from the kernel (the Back Camera)`, software ISP AE
and AWB output, and **nine** deliveries of
`PrimaryScaler: the first picture given (1504x1128 420f)`.  This is verified
real RAW -> kernel `RWFRAME1` -> software ISP -> NV12 -> FigCapture
`PixelBufferHandler` delivery.  Still not verified: visible Camera.app
preview, a still shutter request/picture, or Photos save.  Exposure/focus
commands are still consumed but not applied to hardware.

Still not implemented: continuous sensor streaming and ring switching, auto
exposure/autofocus, a bounded provider, the software ISP,
`/dev/redwood-camera` compatibility/provider, Camera.app preview, still save,
front/tele, or any long-running use.  All claims beyond the TPG diagnostic
and this one-shot RAW capture remain planned.  Detailed commands, hashes and
logs are in `local/runs/20261219-camera-ife-tpg/report.json` (TPG) and
`local/runs/20261219-camera-raw/report.json` (one-shot sensor RAW).
