# Dipper GNSS port

The original Dipper BCM47755 Android executables and firmware are private local inputs. `lhd` initializes the receiver and `glgps` supplies NMEA. The Darwin bridge consumes validated, fresh GGA/RMC fixes from a real character device or the explicitly configured GNSS FIFO.

## Phase 2 implementation

- `apply-linuxkit.py` adapts [ios-linuxkit](https://github.com/DCMMC/ios-linuxkit) at commit `628e71ded1f042e9ec34fe3adab828f1d767654d`. The ARM64 Linux-compatible runtime cross-builds and signs as an iOS Mach-O program without an Android kernel.
- `linuxkit_devices.c` maps only the three GNSS guest device paths to the corresponding Darwin character devices. Real host file descriptors preserve the runtime's read/write, fcntl and poll behavior.
- `stage-android.py` extracts the transitive AArch64 ELF dependency closure from the original, read-only TWRP system/vendor mounts. Android binaries and dependencies must stay under `local/`. The script prefers the verified VNDK-SP 29 copy of `libhidlbase.so` because the main system copy caused medium errors in a previous test.
- `geni_spi.c` implements the polled SDM845 GENI FIFO transfer core. `bcm_link.c` implements MCU_REQ/MCU_RESP wakeup, receive buffering and failure recovery around the existing SSI implementation. Host tests exercise transfer packing, timeouts and reset behavior.
- `apply-xnu.py` links the SPI and BCM link cores into an explicit diagnostic XNU build. `mi8_gnss_stage=1` checks the firmware and clock resources. `mi8_gnss_stage=2` attempts internal SPI loopback with register tracing. `mi8_gnss_stage=3` registers the experimental root-only raw, BBD control and standby character devices; `xnu_board.c.inc` supplies the board pin, PM8998 GPIO16 reference clock, GPIO19 power, and stream controls.
- `guest-launch.c`, `native-launch.c`, `gnss-launch.plist` and `feed.m` provide the planned live path. The native launcher starts separate LinuxKit instances for lhd and glgps with a shared private scratch directory on the existing APFS data volume. The guest launcher is retained for comparison. The native launcher refuses to start if the three required kernel character devices are absent. The launchd job has no automatic activation while the hardware backend is under development.

## Build

Use the existing Mi8Build Linux distribution and its iOS 16.5 SDK. Set `THEOS` and `DIPPER_PROJECT_ROOT` to the existing build directories.

```sh
# The LinuxKit checkout must be at the exact commit indicated above.
bash source/fixes/gnss/build-linuxkit.sh "$LINUXKIT_CHECKOUT" "$RUN/runtime"
bash source/fixes/gnss/build-pipeline.sh "$RUN/pipeline"
MI8_GNSS_STAGE2=1 bash wsl/build-existing-wsl.sh
```

The temporary XNU build overlay is restored on exit. Hardware tests use a RAM payload with `var_apfs=0`, `var_store=0` and `ufs_write=0`; the persistent boot image and user-data partition are not modified by these GNSS experiments.

## Board mapping

The original Dipper DT node `spi@890000/4775_gps@89` specifies CS0, mode 3, 12 MHz maximum, GPIO129 HOST_REQ, GPIO132 MCU_RESP, GPIO143 MCU_REQ and GPIO133 NSTANDBY. GPIO89–92 are QUP4 SPI pins. GNSS power-enable is PM8998 SID0 GPIO19. The DT clock identifiers `0x54`, `0x6c`, `0x6d` resolve to SDM845 Wrap0 S4 and its M/S AHB branches in the original kernel's clock-binding header.

The board power GPIO, pin mux, SPI ownership, polling notifications and `/dev/mi8-gnss-{raw,control,standby}` are implemented in the experimental XNU overlay and require physical validation. The two vendor ELF files have been mapped through their original Bionic interpreter during RAM tests; `lhd` reached its configuration and attempted to open the expected standby and BBD endpoints. Runtime-service compatibility, patch loading and physical satellite acquisition remain separate acceptance gates.

## Evidence

See the local second-phase report for build and RAM test evidence. A successful compilation or a controller firmware read is insufficient to establish a satellite fix. The final acceptance requires continuously fresh NMEA from the physical receiver and a matching iOS CoreLocation update during an outdoor test.

