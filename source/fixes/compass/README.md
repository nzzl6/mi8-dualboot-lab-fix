# Compass heading adapter (iOS 16.5 port)

## December 21 recalibration

The December 20 values below are historical. The old 28-58 uT window rejected
all 47 diagnostics in the new run. A three-axis rotation on this dipper gave
617 stable samples. The fitted center was (-65.58, 37.39, -216.25) uT and
radius 67.90 uT, with 605 samples within 4 uT. The current build uses this
center, a 15 uT tolerance, and low reported confidence. The owner confirmed
rotation tracking. Neither absolute north nor behavior in another magnetic
environment was validated. Do not reuse this calibration on another handset.


`m8heading.m` and `heading-filter.h` started as the cal19 source from the local
Bergamota-fix project (`local-fix/thermal23/magcollect/`). The heading
conversion was corrected on 2026-12-20 from measurements of the actual iOS
16.5 raw path (see the last section). The adapter is a constructor-only
library scoped to a process whose name is `Compass` and whose bundle
identifier is `com.apple.compass`. It:

- reads raw accelerometer and magnetometer samples through `CMMotionManager`;
- subtracts the Mi 8 iOS 16.5 hard-iron bias (in microteslas) and applies tilt
  compensation;
- applies the 20 Hz adaptive low-pass filter;
- substitutes the computed value in `CLLocationManager` heading callbacks and
  `CMMotionManager.deviceMotion` for that Compass process;
- stops its raw feed when the app is no longer active.

It does not modify another app, system-wide permissions, or CoreLocation's
services. The earlier iOS 16.5 probe reported `locationServicesEnabled=0` and
`authorizationStatus=2(denied)`. The adapter's `CLLocationManager` delivery
path retains the reference project's authorization guard, so it waits for a
permitted heading subscription. `Compass` also calls
`startDeviceMotionUpdatesUsingReferenceFrame:` directly; the
`CMMotionManager.deviceMotion` path has no such guard in the adapter. Static
inspection of stock iOS 16.5 Compass showed that it does call
`startDeviceMotionUpdatesUsingReferenceFrame:` and reads `deviceMotion`.
The owner subsequently confirmed that a heading appears and follows rotation
on the phone, both after a RAM boot and after installing the boot image.

The reference binary was arm64e with SDK 16.5. Stock Compass in this project is
arm64 ALL, so `local/scripts/build_compass_adapter.sh` compiles the same source
as arm64 ALL against the existing iPhoneOS 16.5 SDK, then ad-hoc signs it. Its
output is `local/build/compass-fix/m8heading.dylib`, SHA-256
`2eedd476dac56b6c04a6ad480d5ed93dd9c2f5251ecb8850f0c40cc06f8914fb` (78016 bytes
after signing). It is loaded privately as `/redwood/lib/m8heading.dylib` only
for `Compass` via `etc/inject.conf`; the stock immutable Compass executable is
not changed.

The cal19 offsets were fitted on the Bergamota iOS 26 build (its `mag-02` raw
path), not on this final iOS 16.5 kernel's raw samples. On 2026-12-20 the owner
reported the heading swinging around north and south. A diagnostic build of
this adapter logged the `CMMagnetometerData` values inside Compass while the
owner turned the phone through two flat circles; those measurements are in
`local/runs/20261220-compass-diagnose/`.

## 2026-12-20 heading conversion correction (iOS 16.5 raw path)

- `CMMagnetometerData.magneticField` inside Compass is in **microteslas**:
  AK09918's 0.15 uT/LSB must not be applied a second time. The AK09918
  full-scale range is +/-4912 uT. A compass shows 0-360 degrees; the sensor
  itself is a three-axis field vector, and the heading is the one `atan2`
  of the horizontal component.
- The raw stream is **uncalibrated** and includes the phone's hard-iron bias,
  a constant vector added to the Earth field. A flat-only turn cannot
  separate the vertical bias (any centre along the vertical axis fits the
  same circle): the first 2026-12-20 fit gave z = -204 uT and only looked
  consistent for the flat data. The next diagnostic run added tilting,
  which gives the full 3-D fit: centre (-64.87, +6.54, -195.77) uT, corrected
  field 43.3 uT, with 1206 of 1493 samples within 4 uT of that sphere. The
  old cal19 centre (+63.097, -44.494, +202.185) plus its soft-iron matrix
  came from the Bergamota iOS 26 `mag-02` path and was wrong for this stream.
- The conversion is a constant subtraction and `atan2`: `b = (raw.x + 64.87,
  raw.y - 6.54, raw.z + 195.77)` uT, the usual tilt-compensated
  `atan2(eastY, northY)`, normalized to 0-360. No per-sample curve fitting is
  done. Readings whose corrected magnitude falls outside 28-58 uT (normally
  43.3 +/- 1.5 uT) or whose accelerometer magnitude is outside 0.85-1.15 g
  are rejected; those disturbed samples were what made the needle swing
  when tilting. The heading output is **only smoothed**: the raw heading goes
  straight into a plain first-order low-pass (tau 0.12 s), with the change per
  update capped at 15 degrees (300 deg/s at 20 Hz) and a small 2 degree
  angular deadband (hysteresis) so stationary one-to-two-degree sensor jitter
  does not move the displayed heading. There is no median or
  other despike gate and no error-dependent speed-up. (A median-of-three
  despike with tau 0.12 s and a median-of-five with tau 0.22 s / 8 degree cap
  were both tried on 2026-12-20; the owner asked to remove the despike gate
  and keep smoothing only.)
- Raw logs and the fits are in `local/runs/20261220-compass-diagnose/` and
  `local/runs/20261220-compass-fix2/`. The bias is specific to this phone's
  hardware and mounting; a different device or magnetic environment needs
  its own fit. Soft-iron distortion was small and is not corrected. Absolute
  north accuracy against an external reference was not measured.
- The bias is specific to this phone's hardware and mounting; a different
  device, display assembly or magnetic environment needs its own sphere fit.
  Soft-iron distortion was below the noise of the single-turn data and is not
  corrected. Absolute north accuracy against an external reference was not
  measured.
