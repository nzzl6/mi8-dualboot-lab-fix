# iOS 16.5 motion bridge for the Compass port

This directory restores the iOS 16.5 motion data path that was investigated on
2026-12-15 and lets the original Compass process receive synthesized motion
readings. It is an integration of this project's earlier local experiments,
not new upstream dipper-xnu code.

- `apply.py` inserts `probe.c.inc` into `bsd/dev/mi8_rproc.c` and adds the
  host-service `pdm_only` option. It also serializes the sensor-driver mount
  path and bounds the stop path. `wsl/build-kernel-fix.sh` snapshots all files
  it edits (`mi8_hostsvc.c/.h` included), runs the existing APFS, shutdown,
  audio and microphone overlays, then runs this script and builds the kernel.
- `probe.c.inc` is the device-exercised 2026-12-15 `hostrpc-03` integration:
  boot the SLPI sensor PD (`mi8_slpi_start=1`), expose the bounded FastRPC
  host-file listener (`mi8_slpi_rpc_probe=1`), start the sensor preflight
  (`mi8_ssc_compass_probe=1`) and publish the latest accelerometer/magnetometer
  sample through `/dev/redwood-motion`. The three arguments are added by
  `wsl/package-payload.sh`; without them the devices and services compile but
  do not start.
- `compass_hid.c.inc` and `motion_hid_values.h` are preserved here for
  reference. The already-built `libredwood.dylib` in the cleaned root carries
  this bridge: it exposes HID usage `0x03` (accelerometer) and `0x0a`
  (magnetometer) to CoreMotion. The source is not rebuilt by the kernel script.
  The prebuilt library from the prior device-tested root has SHA-256
  `69e2608af306f2deb92382cbf5dca69d3c5511a1a1e4a2a502302c4f635a45ed`.
- The SLPI firmware (`image/slpi_dp.*`, `modem` partition) and FastRPC file
  archive (`fw/ssc-host-files.bin`, 703 files, 468985 bytes in this tree) come
  from the user's phone and stay in the private WSL root; they are not copied
  into this directory.

Earlier device evidence (2026-12-15): CoreMotion inside the real Compass
process returned acceleration and magnetometer samples at about 20 Hz, but no
system `CLHeading`. The 2026-12-19 candidate in
`local/runs/20261219-compass-fix/` uses the same motion bridge and adds the
Compass-process adapter described in `../compass/README.md`. On that date the
owner confirmed a heading reading that updated during rotation both after a
RAM `fastboot boot` and after installing the boot image and rebooting.
