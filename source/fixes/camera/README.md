# Mi 8 camera bring-up sources (iOS 16.5, in progress)

This directory carries the staged rear-camera probe from the project's
2026-12-12..14 experiments, the 2026-12-19 correction, and the 2026-12-19
CSID0/IFE0 test-pattern diagnostic. It is **not a complete camera driver for
iOS yet**: Camera.app is still unsupported in the persistent image. Hardware
identification and a TPG frame-to-RAM diagnostic have been tested in RAM only.

## Files

- `mi8_camera_probe.c.inc` — `mi8cam` staged probe folded into `mi8_rproc.c` by
  `apply.py`; `wsl/build-kernel-fix.sh` applies it after the motion overlay.
  It is dormant unless the cmdline has `mi8_camera_stage=1..3`.
- `apply.py` — injects the probe and the `mi8cam: staged protocol 1` boot-arg
  branch. It also injects `mi8_camera_tpg.c.inc` and accepts stage 4. Existing
  `mi8_camera_start_delay_ms` / `mi8_camera_checkpoint_ms` give observation
  pauses outside the hardware transaction.
- `mi8_camera_tpg.c.inc` — `mi8_camera_stage=4`: a camera-private apps-SMMU
  bank plus six exact IFE stream routes, exact-page 32-bit IOVA window,
  CSID0/IFE0 clock/domain setup, 640x480 RAW8 colour-bar TPG into four frame
  slots, cache maintenance, bounded polling, and rollback/teardown. It does
  not touch the sensor, a regulator or the persistent image.
- `test-mi8-camera-tpg.c` — ASan/UBSan host model for the TPG register/DMA
  sequence and failure/restoration paths. It is not a hardware proof.
- `mi8_camera_raw.c.inc` — `mi8_camera_stage=5`: CSIPHY0 four-lane receive of
  the real IMX363, mode 2 1920x1080 RAW10, CSID0/IFE0 and the same private
  apps-SMMU window, one bounded frame. Its vendor sequence is embedded only
  at build time from `local/android-camera-inputs/imx363-semco-mode2.seq`.
- `mi8-eeprom-extract.py` and the mode headers/tables are retained from the
  earlier Semco/Liteon EEPROM and IMX363 mode analysis.
- `test-mi8-camera-resources.c` is the host fault/resource test with mocks.

## 2026-12-19 correction and evidence

The previous probe wrote GPIO75 through the NORTH tile. Bergamota-fix's
working `3075-dipper-camera-look.patch` pin table lists GPIO75
(`camera_viodd_ldo`) on **TLMM EAST 0x03500000**, and explicitly warns that a
write through the wrong tile resets the phone. With the corrected EAST mapping:

1. `mi8_camera_stage=2` (EEPROM-only VIO path) completed without reset and
   returned `result=5`: address `0x50` did not ACK after VIO alone. This matches
   the reference observation that the EEPROM only answers after the full main
   sensor power sequence.
2. `mi8_camera_stage=3` now performs the complete rear main camera transaction
   (L22 rail query/vote via the existing WIP helper, VANA/CUSTOM/VIO/VDIG pins,
   PM8998 GPIO11, reset, 24 MHz MCLK0, Titan power domain) and reads the EEPROM
   plus chip ID while powered. It logged:
   - `PM8998 GPIO11 type=0x10 subtype=0x10`, channel 195 owner 0;
   - `TITAN_TOP ... ready=1`;
   - `CCI0 EEPROM ack=1 VIO=1 reset=1 SDA=1 SCL=1`;
   - `eeprom bytes=64 fingerprint=0x35da2790`;
   - `IMX363 address=0x1a id=0x0363`;
   - restore result 0, parent clock restore 1, no captured panic, loader alive.

One full-power fingerprint read was obtained. A later repeat RAM boot of the
same diagnostic image failed before EEPROM at the `ldoa22` rail step
(`stage=3 end result=5`; `ldoa22 ready=0 enabled=0` before the vote), showing
that the WIP rail helper is still state-dependent. Replace it with the final
Bergamota `s0_up` single-L22-vote semantics and re-test on owner-confirmed cold
boots. The old EEPROM-only VIO result is deliberately kept
as a negative hardware test, so do not infer stage2 success from the host mock.

## 2026-12-19 stage 4: TPG through CSID0 and IFE0 (RAM only)

`mi8_camera_stage=4` first checks the GCC camera AHB, allocates a 1.2 MiB
buffer and 48 KiB of SMMU tables, then takes an unused SMMU context (leaving
this tree's audio/Wi-Fi banks 43/44 alone) and six free high-numbered SMRs.
It refuses to write SMMU registers if the global state is unexpected,
another route already matches an IFE stream, or there are not enough free
slots/contexts. Only the buffer's 300 4 KiB pages are mapped behind IOVA
`0x40000000`; the next entry is invalid. All MMIO mappings are kept with
their aligned 16 KiB base and span for safe `ml_io_unmap`.

The TPG path uses the Bergamota Mi 8 register constants and order: four
leaf clocks from XO, seven branches, VFE0/CSID0 resets, IFE write master 0,
RDI0 RAW8 colour-bar TPG and four frame slots. Unlike the reference snapshot it
restores the RCG configuration/commands, clocks, branches and SMMU routes.
The hypervisor refuses CBAR restoration on this tree; after revoking all SMRs
and clearing `SCTLR.M`, the helper reports `routes_inert=yes` and
`exact_restore=no` and retains the inert bank until reboot rather than
pretending it was reclaimed.

The v2 kernel succeeded three times in RAM: a warm same-loader run with
earlier sticky banks present (bank 40), then two cold `fastboot boot` runs
(bank 42).  Every run produced the same frame:

- `BUF_DONE` after 43.9 ms warm / 45.4–45.8 ms cold; slot 0 fully written
  (307,200/307,200 bytes,
  FNV-1a `0x2cc819c5`); slots 1–3 stayed `0xa5`; sampled rows/columns show
  the reference's 80-pixel `0x00`/`0xff` colour bars;
- context FSR `0x400` only (format field), global GFSR `0`, no translation
  fault; CSID RDI0 status `0x1ff8`;
- clock restore `yes`, routes inert `yes`, buffer and tables freed, no panic;
- `stage=4 end result=0` and `tpg result=0`.

The warm run stayed alive about 80 s and returned cleanly on `oem stop`. An
initial cold run stopped only 5 s after stage 4; the freshly booted system
did not hand back in time and was logged as `hung` after the TPG had already
passed. A second cold run waited about 90 s after stage 4 and returned
cleanly (`returned 1386251 0`) with no panic. The shutdown log still records
an independent mi8gpu SMMU sticky-CBAR restore mismatch, but no longer blocks
the return.

In the cold run the hypervisor refused CBAR restoration (bank 42 remains
`0x1f300`) and refused restoring the six free slots' S2CRs from translate
(`0x2a`) back to FAULT (`0x200ff`). SMRs had already been invalidated and
`SCTLR.M=0`, so they are inert; it is why the log says `exact_restore=no`.
The warm run showed the same sticky CBAR behavior for bank 40.

The host model passes 18 scenarios (success with sticky CBAR and/or sticky
FAULT restore, five
write-before-hardware refusals, rollback, clock/branch/block timeouts, late
WM0 update ack, bounded frame timeout, SMMU fault and TLB timeout). The old
90 resource-fault scenarios and 129 mode cases still pass. See
`local/runs/20261219-camera-ife-tpg/report.json`.

## 2026-12-19 stage 5: real IMX363 RAW10 (one-shot, RAM only)

Stage 5 replaces the CSID TPG with CSIPHY0 and the real sensor. It sets PLL2
to 960 MHz and PLL3 to 384 MHz, the five CSI/IFE clock generators and nine
branches, the CSIPHY0 four-lane table (settle 17), a two-L3 apps-SMMU window
for the 2.85 MiB frame-plus-guard buffer, VFE0/CSID0 RAW10 (DT 0x2b), then
powers the IMX363 through the proven pins/PMIC/rails, checks ID 0x0363,
writes all 100 local mode-2 sequence records, sets frame length 0x099c and
exposure 0x04be and takes one frame. `apply.py` embeds the private Android
sequence at build time; it is not kept in the public source tree.

Clean cold-boot v3 RAM result (`stage=5 end result=0`, loader returned
1391060 0, no panic):

- PLLs locked, CSIPHY0 0x10000000, ID 0x0363, sequence 100 records / 0 NACK;
- WM0 BUF_DONE about 34 ms after stream-on, SMMU FSR 0x400 only, GFSR 0;
- CSID RX 0x4003ff, RDI0 0x1ff8, VFE bus 0x4/0x1/0;
- 2,591,986 / 2,592,000 bytes changed from 0xa5, guard changed 0,
  FNV-1a 0xab456ea7, row means 26 24 24 25 21;
- `raw result=0 frame_done=1`; clocks restored to quiescent, SMR invalid and
  SCTLR.M=0, CBAR sticky as in stage 4; table and buffer freed.

An earlier cold v2 run captured the same geometry with different pixel
statistics (2,591,993 changed, FNV 0x5baee2c7); its `frame_done=0` was only a
bookkeeping bug in the scan, fixed in v3. An earlier path-bug run reached the
sensor ID, skipped the missing sequence and returned result 5 safely without
panic. This is **one-shot** capture: no continuous ring, exposure loop,
autofocus, software ISP, provider, preview or still save yet. Logs and hashes
are in `local/runs/20261219-camera-raw/report.json`.

Stage 6 (`mi8_camera_stage=6`) runs the same mode-2 sensor path continuously
with three buffers.  RAM result: 60/60 frames, each slot delivered (changed
bytes 2,588,365 / 2,588,256 / 2,588,294, all guards 0, three different
FNV-1a values), 59 intervals min 32,660 us / max 33,915 us / total
1,963,358 us (~30 fps), SMMU only FSR 0x400, no panic, loader returned
1219670 0.  It advances WM0 to the next IOVA after each done and clears the
done status.  This is still a bounded kernel loop, not a user-accessible
camera device: no AE/AWB/autofocus and no provider integration yet.  The
root's existing `libredwood-media.dylib` includes software ISP symbols and a
`/dev/redwood-camera` FigCapture provider, but it is built for the POCO X5
Pro and must not be presented as Mi 8 support.  Evidence:
`local/runs/20261219-camera-raw/run-04-stage6/`.

No persistent camera image was written.  The script default now waits 60 s
after the stage before `oem stop`.  Long-running/ISP/userspace validation is
still required.

## What is still missing

The probe identifies/powers the rear main sensor, stage 4 captures the
CSID's own TPG, and stage 5 captures one real IMX363 mode 2 RAW10 frame
through CSIPHY/CSID/IFE. Continuous streaming, exposure/autofocus, ISP, all
three cameras, the kernel
frame/control ABI expected by the existing `libredwood-media.dylib` provider,
preview and still save are not implemented. Bergamota-fix patches
3077..3092 remain the reference for those later stages. No persistent camera
boot was written; only RAM diagnostics passed.

Logs and exact hashes are in `local/runs/20261219-camera-fix/report.json`.

## 2026-12-20 native resolution and rear autofocus follow-up

The stage-7 provider now accepts the AK7372 focus command (4) and reports the
acknowledged lens code in `RWFRAME1`. VAF uses Dipper GPIO26/SOUTH and the
module's 8-bit I2C address 0x18, with one-byte register addresses; commands are
consumed on the capture thread so that the lens and exposure writes cannot
interleave on the bit-banged bus. The lens is walked in bounded steps and
returned toward its rest position before VAF is removed. The provider uses
the Annibale contrast-search, completion-notification and frame-status logic.
Set `mi8_camera_af=0` to disable the motor at boot for comparison.

The default kernel build still uses the proven 1920x1080 mode 2. A separate
experimental native kernel build is selected with `MI8_CAMERA_NATIVE=1` and
`MI8_CAMERA_MODE0_SEQ` pointing to an owner-supplied sequence extracted from
the local Semco module with `Bergamota-fix/tools/camera/camx_v1.py --seq 0`.
It uses the Bergamota 3085 half-rate mode 0 (4032x3024, 5040-byte RAW10 stride,
3140 frame lines, settle 16), maintains three guarded DMA slots in stage 7,
checks the sensor's output dimensions before streaming, and publishes the
matching frame metadata. This is a native-resolution **continuous capture**
candidate; the dedicated mode-switch still capture is future work.

Stage 5 of the native candidate passed on the Mi 8 in RAM: 100/100 sensor
sequence writes ACKed, WM0 BUF_DONE, 15,240,930 of 15,240,960 bytes changed,
guard changed 0, SMMU FSR 0x400/GFSR 0, stage result 0 and clean loader return.
The stage-7 probe exercises reported lens positions and full-resolution
frames. The boot flag `mi8_camera_fast_save=1` requests speed-priority still
capture for an A/B timing run. The HEVC encoder remains software VCPHEVC;
encoding speed must be measured separately from the sensor-resolution change.

Artifacts, logs, build scripts and actual verification results are local in
`local/runs/20261220-camera-af-native/`.

### RAM readback follow-up

The later camera overlay implements the guarded-slot read approach described
by the K90 camera DMA/readback investigations. While a userspace read is in
progress its slot is reserved, the capture thread selects another slot, and
the final teardown waits for the read before freeing the DMA allocation.
The CPU caches are synchronized just before the direct `uiomove`; the
published timestamp, exposure, gain and lens position belong to the selected
completed frame. No per-frame intermediate kernel allocation is needed.

For a RAM diagnostic only, `mi8_camera_keep_raw=1` reserves a contiguous
buffer at camera-device creation. `HAKIOS_CAMERA_KEEP` takes an exact
`RWFRAME1` header and RAW10 payload, validates their identity and exports that
record to the loader's existing recording interface. After a clean RAM run,
`local/scripts/read_camera_ram.py` retrieves the record through `oem recording`
and `get_staged`, compares the frame sequence, focus, size and FNV against
the kernel log, and generates an independent Bayer-cell preview. The
automatic probe samples seven lens positions and retains the measured
contrast maximum. Scope and observations are in
`local/runs/20261220-camera-af-native-v4/`.
