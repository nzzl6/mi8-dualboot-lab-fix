# Dipper RAM integration

Run from the repository root in the existing Mi8Build WSL environment.
This is a local reproduction path for the paired iOS 16.5 inputs. It requires
the existing dipper-xnu work tree, Theos SDK, camera provider sources and
build script under local/, the original UFS inspection copy, and the dated
local inputs enumerated in tools/package-mi8-integration.py. Keep these private.

    bash wsl/build-mi8-integration.sh unique-run-id

Use a new ID per build. The script runs the host fixtures and builds the kernel,
Compass adapter, camera libraries and live GNSS pipeline. It creates integrated.bin,
manifest.json and build logs in local/runs/<id>. It never contacts the phone.
The manifest covers payload sections. Preserve a report.json for each actual run.
The live GNSS path uses the existing LinuxKit runtime and has no replay track.

## Optional tests

* MI8_APFS_TEST=1 embeds a per-build nonce. Boot the exact same payload twice
  with the verified gps27.img RAM loader. Look for create/sync/reopen on the
  first boot and prior boot readback/cleanup on the second boot. A third boot
  creates the marker again. This exercises 4096 bytes on ufs_darwin_var.
  It does not simulate a controller failure. Default builds omit this job.
* MI8_METAL_PROBE=1 uses the paired local gps45 bundle, AIR library, VectorKit shader library, Maps
  adapter and mobile probe. Check system device creation, completion status,
  actual readback pixels and visible map tiles separately. Keep this experimental
  option off for normal builds.

* MI8_NATIVE_METAL=1 (the integration default) links the native Dipper plugin from the existing pinned
  build, includes the framebuffer changes and GPU timeout diagnostics, and
  sets metal_all=1 with fb_native=1. MI8_METAL_ZERO_COPY=1 opts into
  experimental fb_native=2 scan-out. The independent fallback ring passed a Maps visual check.
  Leave it unset or use 0 for the three-buffer baseline.
  MI8_CA_COMPOSE=1 with MI8_METAL_ZERO_COPY=1 requests CA_DISABLE_DETACHED=1
  and CA_FORCE_DOUBLE_BUFFERING=1 for the window server. Verify caenv logs,
  Maps visuals and changes in direct/fallback counters before claiming GPU
  composition. The CPU compositor remains available for ineligible frames.
  See [Metal validation](features/metal.md). Use this with the native VectorKit input.
  It is mutually exclusive with MI8_METAL_PROBE. Confirm native Metal use in
  a process outside the former allowlist, then check launch and exit behavior.
  The native library must include the A630 20-bit IB-size splitter. Integration
  checks the build stamp against the splitter sources and built static library,
  rebuilding stale libraries before linking the plugin.

* OpenGL ES is already supported by the existing Dipper stack. Keep its
  standard path and investigate WebGL in WebKit separately. If the native
  Metal build directory contains artifacts from the former GL-over-Metal
  experiment, rebuild with `bash wsl/build-hakios-metal.sh` before integration.

## Wi-Fi and GNSS location

The integrated build enables the shared position provider and the root-only
Wi-Fi scan overlay by default. Set MI8_NETWORK_LOCATION=0 for a GNSS-only
comparison build. Location Services must be enabled for Wi-Fi queries or
position publication. The Wi-Fi provider uses beaconDB over HTTPS. It sends
up to 12 eligible neighboring AP BSSIDs, signal strengths and observation
ages, excluding local/multicast addresses and _nomap networks. When fewer
than two APs are usable, the provider queues a passive scan only when the
station is idle and permits a coarse IP fallback.

Valid GNSS updates supersede the network estimate for five seconds. After
GNSS loss it falls back to a still-fresh Wi-Fi estimate or queries again.
The Wi-Fi estimate expires after 100 seconds and is cleared on interface loss
or when Location Services is disabled. Native iOS per-app Precise Location
authorization remains managed by locationd.

For device acceptance, build with MI8_LOCATION_TEST=1 to link the existing
Compass observer into the heading adapter, sharing its single injection entry.
The Preferences adapter exposes location availability to the original
PUIPrivacyController, which creates its native location row and icon.
With Location Services off, expect no requests or delivered
positions. Enable services, connect Wi-Fi and verify HTTP result, a network
fix and the Compass callback. Toggle Compass Precise Location off/on and
record authorization mode, accuracy and callback age without coordinates.
Obtain an outdoor live matching GGA/RMC fix, check GNSS selection, then lose
the signal and verify fallback. Confirm native reduced-accuracy behavior
while GPS is active before claiming per-app precision validation.

## Device acceptance

Verify dipper identity and the existing APFS volume before RAM boot. Preserve
Wi-Fi and the existing data volume. Check native Location Services on first
entry, real satellite fix and fresh CoreLocation updates separately. Rotate
Compass through north and tilt. In Camera, let each lens stabilize, tap near
and far targets on 1x, capture at 1x, 2x and front, then return to 1x. Correlate
sensor names, focus duration and saved images. Rapid session cancellation
during startup alone cannot validate or disprove capture. Record observations
without publishing coordinates, identifiers or device logs.

## RAM launch time

DT2 originally captured a fixed December 19 epoch. Packaging now replaces
that value. For an older integrated.bin, run the command below immediately
before staging and use the newly printed filename. The script validates each
section against manifest.json, changes only the ten epoch digits, writes an
exclusive new file, and prints its SHA-256. It never accesses a device.
The first and second APFS probe runs must retain the same ramdisk nonce.

    python3 tools/mi8-refresh-epoch.py local/runs/unique-run-id

## Dipper Wi-Fi

The combined build enables the December 15 TKIP patches in order, under the
existing WSL build lock. MI8_TKIP=0 omits them. On December 21 the mixed
WPA/WPA2 access point negotiated CCMP unicast and TKIP group traffic, and
Safari loaded a fresh page. This does not certify WPA1 or TKIP unicast.
The WSL source and ath10k object are restored after building.

MI8_WEP=1 with MI8_TKIP=1 selects experimental static WEP40/104, open-system
authentication only. It accepts raw 5/13 byte keys with index 0 through 3
and refuses RSN or WPA vendor elements. Do not use WEP for sensitive traffic.
The shim assumes the Apple80211 cipher IDs from OpenIntelWireless/itlwm
include/Airport/apple80211_var.h. Confirm against an actual iOS join request.
WPA3-only remains unsupported. The custom station lacks SAE and management
frame integrity processing. The ath10k set_key callback returns 1 for BIP
to request software processing. Do not advertise PMF on that basis.

## Safari WebGL RAM candidate

Build from the existing Mi8Build WSL environment with:

    MI8_NATIVE_METAL=1 MI8_WEBGL_PROBE=1 bash wsl/build-mi8-integration.sh unique-run-id

The package sets metal_all=0 and metal_webgl=1 to add WebKit.GPU to the existing native Metal process permissions. Follow the pixel and log checks in [WebGL](features/webgl.md).
The WebGL candidate also serves its bundled probe on the phone at http://127.0.0.1:8765/ as mobile. Use /?api=webgl or /?api=webgl2 to isolate a context. Compare the reported pixels and visible triangles.
MI8_WEBGL_PROBE=1 also builds the WebKit GPU device adapter with the hash-checked local/runs/20261220-gnss-spi3/gps36/metal-version.h for 20F66. Check the mi8-webgl registration and device class in the USB log before interpreting the Safari pixels.

The loopback probe displays cumulative events received from the WebKit GPU adapter since service startup. Read the event list alongside each API result. Missing events can also mean loopback delivery failed.

## Dipper USB RAM builds (2026-12-22)

Use Mi8Build in the lab repository with the sibling `res/hakios-alioth` checkout present.
Each command requires a fresh run ID. These commands build XNUP payloads only.

    MI8_USB_PROBE=1 bash wsl/build-mi8-integration.sh usb-readonly-ID
    MI8_USB_MODE=3 bash wsl/build-mi8-integration.sh usb-mux-ID

The default remains USB 0. Use a private dipper EFI copy with `reconnect.py` then
`handoff.py` applied to loader.c, once each. Build the EFI and dipper FV with the
matching local toolchain. Preserve the original EFI. The tested RAM wrapper uses
the historical payload-dt2.bin as the resident XNULOADER entry. Do not run that
payload directly. After confirming dipper, RAM boot the verified wrapper, confirm
xnuloader idle, stage the selected integrated.bin and check success before oem run.
Keep the complete payload separate from the wrapper to stay within its size limit.
Never supply usbfree manually. USB 3 drops the loader link and requires a fresh
RAM boot for USB 0. The probe leaves the link active for oem log and get_staged.
USB diagnostics omit optional camera tuning to fit the 608-byte EFI command line.

The SMMU unit test builds with `cc -std=c11 -Wall -Werror source/fixes/usb/test-dma.c -o /tmp/test-mi8-dma`.
Run /tmp/test-mi8-dma before device testing. The on-device status job samples
kern.mi8_usb_stage into /private/var/log/mi8-usb.log (1 MiB limit). Stages 1–5
cover handoff, mapping, clocks, SID and device role. Stage 6 means DMA ready,
7 means DWC3 started, 100–115 encode device events. On the halt-test build,
open http://127.0.0.1:8766/ in Safari on the phone for a numeric snapshot.
Stage -60 means the SID or context was unavailable, -61 a halt failure,
-62 an invalid page address, -63 a changed mapping, -70 through -80 a register
readback mismatch and -82 a routing failure. The first halt build grouped TLB
and fault checks under -81. The FSR build separates -81 (sync timeout), -83
(context fault) and -84 (global fault). Stage 102 means DWC3 connection done.
It does not prove a successful lockdown session. The USB 0 history build reports
aggregate close counts in the loader log under mi8usb-history.
On Windows, run `python tools/mi8_apple_check.py` to query the local Apple service.
Only one connected Apple USB device with the expected product ID is queried.
The check never accepts trust or reads pairing records.
Mode 3 uses the reference userspace usbmux and copies `bsd/netinet/tcp_usrreq.c`
to the run directory before patching; the build restores it on exit. The patch
reports only the process holding `/dev/hakios-usb` as kernel PID 0 to lockdownd,
as AppleUSBDeviceMux does. This is separate from the credential files; no keys
or pairing records are installed by the build.
`python tools/mi8_apple_session.py` observes the native Windows Apple service;
only its explicit `--pair` option asks that service to start formal pairing.
The phone shows the system "Trust This Computer" prompt; the user must accept it.
See [USB validation](features/usb.md) before using the experimental modes.
