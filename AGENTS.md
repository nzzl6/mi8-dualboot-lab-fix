# Agent entry point

Read README.md, docs/AGENT-REPRODUCTION.md, docs/IOS-REPRODUCTION.md, docs/PORTING.md and docs/STATUS.md before changing a device. Inspect Git changes; preserve local work and backups. Never infer device identity from a screenshot alone.

The repository contains UI source and integration guidance, not an iOS distribution or a universal phone ROM. Treat profiles as data, not proof of hardware compatibility. Only dipper has historical device evidence; public external-font components were not reflashed. Other targets require their own validation.

Obey the owner's actual authorization. Complete read-only inventory, backup validation, layout/slot analysis and RAM boot before proposing a concrete flash. A request to read this repository does not authorize erasure, repartitioning, unlocking or flashing. Once specifically authorized, carry out the reviewed scope without inventing extra approval steps. Never reuse Mi8 LBAs, physical addresses, PMIC reset code, calibration files or partition GUIDs on another device.

Keep all Apple system inputs/SDKs, private firmware, IPA files, archives, logs and font software in local/. No credentials or device identifiers in commits. Do not download arbitrary binaries to replace missing source builds. Follow the pinned upstream instructions and preserve notices. Before public release run tools/audit_publication.py; explicitly stage reviewed paths, never git add .

For each stage write local/runs/<id>/report.json with input hashes, tool versions, actual commands, exit codes, observed evidence and unresolved issues. Distinguish host-tested, device-tested and planned. Never claim a completed flash based on fastboot OKAY alone. Do not silently change pinned versions or write a fixed-address generic flasher.

Read docs/FROM-ZERO.md and docs/MATERIALS.json before reproduction. Inventory local inputs before asking for missing paths. Report the exact failed stage; a menu-only boot is not an iOS installation. Never claim this guide has a fresh-device end-to-end certification.

## Feature documentation and progress tracking

Follow the feature-oriented documentation structure of [ios-sunfish](https://github.com/Yofuness/ios-sunfish). For every subsequent feature, port, fix, investigation or validation, maintain the corresponding documentation under `docs/` as part of the same task, including when an attempt fails or remains incomplete.

- Keep dedicated feature documents in `docs/features/<feature>.md`, grouped by subsystem. Use stable names such as `boot.md`, `storage.md`, `display.md`, `gpu.md`, `metal.md`, `touch.md`, `wifi.md`, `bluetooth.md`, `audio.md`, `camera.md`, `power.md` and `apps.md`. Reuse the relevant document when revisiting a feature.
- Record the date, affected feature and device, observed problem, diagnosis, attempted changes and relevant source paths, build or test results, evidence, current limitations and remaining work. Preserve useful failed attempts and their outcomes to inform future investigations.
- Use `docs/STATUS.md` as the feature status index. Update the affected entries with the latest date, a concise result, a link to the feature document and one of these states: working, partial, broken or not started. Qualify the state by the actual validation level (planned, host-tested or device-tested).
- Maintain shared build, installation, integration and validation procedures in the existing topical documents under `docs/`. Link to relevant feature documents when appropriate. Preserve historical records and avoid duplicating detailed investigations across documents.
- Keep raw logs, sensitive device details and private materials in `local/`. Feature documents should summarize reproducible evidence and refer to the corresponding run report without publishing private data.
- Before finishing a task, verify that the affected feature documentation and status index reflect the actual outcome, including unresolved issues and the next steps needed to validate or finish the feature.

## Local build and test host

Use the existing Mi8Build WSL distribution on the authorized local Windows account that owns it. WSL distributions are registered per Windows account, so an isolated agent account may report that Mi8Build is missing. Check the execution identity; do not switch to another user's account without authorization.

```text
wsl.exe -d Mi8Build
cd /path/to/mi8-dualboot-lab-fix
```

For a read-only check from local PowerShell (use your checkout path):

```powershell
wsl.exe -d Mi8Build --exec bash -lc 'cd /path/to/mi8-dualboot-lab-fix && pwd'
```

Build in WSL. Set `DIPPER_PROJECT_ROOT` to the prepared `dipper-xnu` work tree (and `THEOS` if it is not at `$DIPPER_PROJECT_ROOT/local/theos`); the integration scripts default to `$HOME/dipper-xnu`. Run the Windows fastboot executable on Windows for USB device checks.
