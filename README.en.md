# Mi 8 Dualboot Lab Fix

> **Hardware status (2026-12-23): the Xiaomi Mi 8 used for development has a damaged USB port and can no longer connect to a computer. USB-dependent device validation (USB 3 payload tests, pairing, flash/read-back verification and further debugging) is paused until the hardware is repaired.** The results and reproduction steps below are the record up to that date; unverified items remain unverified.

Android / iOS 16.5 (`20F66`) dual-boot and hardware-porting experiment archive for Xiaomi Mi 8 (`dipper`, Snapdragon 845). The full, current record is the [Chinese README](README.md); this page is a short English overview.

## Purpose

The repository preserves the public dual-boot menu and upstream `dipper-xnu` route, and collects local source patches, build entry points, host tests and device reports for touch, display, Adreno 630, Wi‑Fi/Bluetooth, compass and location, camera, audio, power and storage. It is a research project, not a one-click installer or a daily-driver distribution. Evidence covers only the maintainer's `dipper` (8 GB / 128 GB); other devices and clean-host end-to-end installs are untested.

## Upstreams and attribution

- [Hercules-Zhaoziyi/mi8-dualboot-lab](https://github.com/Hercules-Zhaoziyi/mi8-dualboot-lab): SimpleInit/LVGL dual-boot menu, EFI/FFS components, installer and public documentation (`9dfb6f9`).
- [youzjuzi/dipper-xnu](https://github.com/youzjuzi/dipper-xnu): iOS 16.5 XNU `8796.121.2`/Darwin `22.5.0` port, drivers, `xnuloader` and userspace reference (`5fcd752` in `UPSTREAM_SOURCES.json`).
- [oosexgang/hakios-xnu-kernel](https://github.com/oosexgang/hakios-xnu-kernel), `hakios-metal`, [UniXNU/NativeMetal](https://github.com/UniXNU/NativeMetal): HackiOS base and native Metal → AIR/Mesa → Adreno PM4 route.
- [xiongnemo/hakios-alioth](https://github.com/xiongnemo/hakios-alioth): iOS 16.5 Alioth kernel/userspace reference for camera provider/software ISP, display layers and scan-out, GPU/IB and USB usbmux/Lockdown.
- [Yofuness/ios-sunfish](https://github.com/Yofuness/ios-sunfish): WebGL/ANGLE diagnostic reference (not yet working on dipper).
- edk2-porting/edk2-sdm845, TianoCore edk2/edk2-platforms, BigfootACA/simple-init: UEFI and menu foundations pinned in `UPSTREAM_SOURCES.json`.

Local additions are kept as patches and documentation here; they are not claimed to be merged upstream. Exact provenance and licenses are in `source/fixes/PROVENANCE.md`, `README.md`, `LICENSE.md` and `THIRD_PARTY_NOTICES.md`.

## Status at 2026-12-23 (including owner confirmations on that date)

Most ported features are **partial**: verified in RAM-booted payloads, but not all are integrated into a formally installed image. See [docs/STATUS.md](docs/STATUS.md) and [docs/features/](docs/features/) for dates and limitations.

| Area | Device-verified result | Still open |
| --- | --- | --- |
| Boot / dual-boot / storage | Formal boot install and readback existed on 12-19; RAM boots reach SpringBoard; ~12 GiB writable APFS with cross-boot readback | Latest joint payload was not formally installed; UFS fault recovery, power loss and long-term stability |
| Touch, display, buttons, power | Menu touch, FTS touch, brightness, torch, haptics, buttons, RAM shutdown to `xnuloader`, RTC/time refresh | Latest joint multi-touch and long-run regression, sleep/wake and charging endurance |
| GPU / native Metal / Maps | Native Metal on Adreno 630; split oversized PM4 IBs; independent fallback ring fixes flicker; Maps display/drag/zoom/repeated exit normal | Other apps, stress/long run, full GPU recovery; WebGL/Safari still fails (`0x9242`) |
| Camera | Front and rear preview, 4032×3024 JPEG stills visible in Photos, ~0.66–0.73 s fast AF, front orientation fix | Telephoto capture, flash On/Auto, video recording, cross-reboot and latest joint-candidate regression |
| Compass / motion | SLPI/FastRPC/IOHID accelerometer and magnetometer, cal19 compensation, WMM2025 declination, Compass degrees restored with location | Absolute heading accuracy, poses/magnetic environments, system CoreLocation heading, power |
| Wi‑Fi / Bluetooth / location | WPA2 and mixed CCMP-unicast + TKIP-multicast joins, IPv4 and HTTP 200; Bluetooth media audio historically; original Location Services UI, beaconDB coarse (IP fallback) location and **owner-confirmed location working on device (2026-12-23)** | WPA3/PMF/enterprise, long-term Wi‑Fi, latest Bluetooth regression, BSSID/precision/source details and a logged satellite fix |
| Audio / microphone / recording | Speaker playback and volume, historical Bluetooth media audio; microphone capture overlay builds; **owner-confirmed recording working on device (2026-12-23)** | Full-duplex calls, earpiece, Bluetooth microphone/calls, recording quality/long-run scenarios and formally installed-image regression |
| Apps / USB host | Two test IPAs start and survive reboot; settings/photos work. USB enumerates `05AC:12A8`, Apple service lists it, 62078 returns lockdownd `QueryType` and readable version/name | App Store/FairPlay services, pairing/“Trust This Computer”, i4Assistant and other third-party Apple device managers |

## Reproduction

1. **Public UI/Android handoff components only** (host build, no phone partition writes):

   ```bash
   python tools/prepare_sources.py --dest local/edk2-sdm845
   bash tools/build_ui_components.sh
   python tools/package_components.py --workspace local/build-ui/workspace --out dist/ui
   ```

   See [docs/BUILD.md](docs/BUILD.md), [docs/INSTALL.md](docs/INSTALL.md) and [docs/FONTS.md](docs/FONTS.md). EFI/FFS files are integration components, not boot images.

2. **RAM experiment payloads in an existing Mi8Build WSL tree** (requires legally supplied local SDK, firmware, system/root inputs and pinned build work tree):

   ```bash
   export DIPPER_PROJECT_ROOT=/path/to/prepared/dipper-xnu   # default: $HOME/dipper-xnu
   bash wsl/build-mi8-integration.sh my-run-id
   ```

   Outputs `integrated.bin`, `manifest.json` and logs in `local/runs/my-run-id/`. Verify hashes, stage the payload under a verified RAM loader (`xnuloader`) and run it; do **not** flash during this step. Options and acceptance checks are in [docs/MI8-INTEGRATION.md](docs/MI8-INTEGRATION.md).

3. **Full iOS 16.5 + Android dual-boot from zero**: follow [docs/FROM-ZERO.md](docs/FROM-ZERO.md), [docs/IOS-REPRODUCTION.md](docs/IOS-REPRODUCTION.md) and [docs/INSTALL.md](docs/INSTALL.md). Back up and verify first, prove the combination in RAM, then write only explicitly authorized partitions and read back the whole candidate.

No Apple IPSW content, proprietary firmware, SDK, IPA, full boot image, device backups, keys or user logs are committed. The public Release UI components are separate from the newer RAM-only experiments. See `README.md` for the complete purpose, achievements, directory map, safety boundaries and attribution.
