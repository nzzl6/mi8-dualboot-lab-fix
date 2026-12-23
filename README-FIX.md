# Mi8 Dualboot Lab Fix

针对小米 8（dipper）的 Android / iOS 16.5 双启动整理版。保留原菜单源码、安装器、构建工具，以及 2026-12-14 R4-BT5 成功路线中的关机、Wi-Fi、蓝牙修复；2026-12-19 已加入并经实机确认指南针修复。

## 功能与历史证据

| 功能 | 整理版本依据 |
| --- | --- |
| iOS 关机 | PSCI SYSTEM_OFF、保留临时 devfs 和只读系统根挂载的关机修复 |
| Wi-Fi | R4 的扫描、认证应答、RSSI、自动加入修复 |
| 蓝牙 | R4-BT5 5 秒启动参数、设备名称及 Bluetooth HAL 用户空间修复 |
| APFS 持久数据 | 配套 UFS 数据切片、init 和 loader mailbox v4 |
| 菜单及安装器 | mi8-dualboot-lab 9dfb6f9 |

基线 dipper-xnu 5fcd75220a6bec12f55e2c8284f4d0854c73c24c。无线补丁来自 R4 source-export。历史记录明确记录 R4-BT5 的自动加入、耳机声音及名称、提前启动。关机及 APFS 在历史构建中由 overlay 注入，因此保留其原始逻辑与编译脚本。设备历史测试不等同于本整理版已重新编译或重新真机测试。

## 目录

- source/simple-init、device-adapters、edk2-integration：双启动菜单及平台集成。
- source/dipper-xnu：固定上游清单、补丁、构建工具及原版文档。
- source/fixes：关机、无线用户空间、共享音频及 APFS 补充实现。
- wsl：依赖安装、源码准备、编译及载荷打包脚本。
- installer：原项目安装器。

大型 WSL 虚拟磁盘、系统镜像、SDK、固件转储、重复编译树及 WSL 原始现场未纳入。2026-12-19 从历史 WSL 实验恢复了 motion 桥源码，cal19 适配器源码置于 `source/fixes/compass/`，摄像头诊断源码与修正置于 `source/fixes/camera/`；Apple 系统输入和设备特定材料仍只保存在 local/ 或现有 WSL 环境中。

## WSL 编译

使用 Ubuntu 26.04 x86_64 普通用户。建议在 WSL Linux 文件系统使用本目录的源码副本，以支持权限、符号链接和编译速度。首次安装请按实际软件源核对 LLVM 21 包。

```bash
bash wsl/install-dependencies.sh
bash wsl/prepare-sources.sh
```

按 [XNU 外部输入](source/dipper-xnu/docs/build/INPUTS.md) 放置固定版本 SDK、Theos、Linux 源码归档等，并执行其 [构建指南](source/dipper-xnu/docs/build/BUILD.md) 中的依赖准备（xnu-deps/setup.sh）。然后运行：

```bash
bash wsl/build-kernel-fix.sh
bash wsl/build-init-loader.sh
```

后者要求 userland 的 obj/mini.o 和 obj/start.o 已通过上游用户空间构建生成。按 [用户空间指南](source/dipper-xnu/docs/build/USERLAND.md) 准备 iOS 16.5 系统输入、设备固件和 root 目录，再将配套 init 放入 root/sbin/init：

```bash
bash wsl/build-radio-root.sh /path/to/new-radio-output /path/to/prepared-root
bash wsl/package-payload.sh /path/to/kernel /path/to/root.apfs /path/to/flashboot.apfs /path/to/cmdline.txt /path/to/output.bin
```

编译脚本输出实际 run 目录；使用其中的 kernel 和 loader，不混用原版 mailbox v3。DIPPER_PROJECT_ROOT 可指定已按本项目补丁准备的另一 Linux 源码树。请使用实际 GPT 参数配置 loader；设备特定 GUID、原机 boot 和字库需自行提供。

菜单编译及组合见 [BUILD](docs/BUILD.md) 与 tools/compose_dipper_boot.py 的 --help。组合 boot 还需匹配的 UEFI、BootShim 和原厂 boot；原 R4-BT5 私有整合脚本及二进制不在当前导出中，需依据目标布局重新验证。

本目录已整理源码及构建入口；2026-12-19 已按最终修复路线重建内核、生成指南针候选，并完成 RAM 启动、正式写入回读与重启后指南针实机确认。

## 指南针修复（2026-12-19，实机确认）

参考 `../Bergamota-fix` 的 cal19 方案，本项目把此前 iOS 16.5 的 SLPI/FastRPC/IOHID 传感器实验重新并入最终内核修复路线：`wsl/build-kernel-fix.sh` 现在同时应用 `source/fixes/motion/`，`wsl/package-payload.sh` 自动加入 `mi8_ssc_compass_probe=1 mi8_slpi_start=1 mi8_slpi_rpc_probe=1`。`source/fixes/compass/m8heading.m` 是 Bergamota-fix cal19 源码，重新以 arm64 ALL 编译并用本项目的 `etc/inject.conf` 仅向 `Compass` 进程加载；诊断用的旧 probe/observer/location-UI 库已从 root 中移除。

新候选保存在 `local/runs/20261219-compass-fix/`：

- `boot-dipper-compass-fix.img`，66,637,824 字节，SHA-256 `ace5657da3c17dcecd6a1bbd02f4102c1cab49dd9492cc4a5cf09b92c1647745`
- 内核 SHA-256 `3e449edde73b7561b06a33b51415addcea58c1f81be12d64e9efe1358c73631b`；root APFS SHA-256 `f4c23f8537694d6737396ff17ee946f33d12aae67b0e7cb16d492f1109765d31`
- `m8heading.dylib`（arm64，SDK 16.5）SHA-256 `2eedd476dac56b6c04a6ad480d5ed93dd9c2f5251ecb8850f0c40cc06f8914fb`

`candidate-verification.json` 记录 Android boot 头、gzip 往返、XNUP 条目、APFS 回读和旧已验收镜像未被覆盖的检查；构建脚本结束后已确认共享内核源恢复。设备接入后先用 `fastboot boot` 临时加载该候选（只写内存），机主确认进入 iOS、打开指南针有读数且转动时更新；随后在 TWRP 中只写 boot 分区，写前保存 64 MiB 整分区备份 `local/runs/20261219-compass-fix/boot-before-install.img`，写后前缀 SHA-256 回读等于 `ace5657d…`，GPT 主/备哈希前后不变。机主重启后再次确认进入 iOS，指南针仍有读数且随转动更新。详细命令、退出码和边界见 `local/runs/20261219-compass-fix/report.json` 与 `install-report.json`。

这是短时定性确认：已确认菜单自动进入 iOS 和指南针相对转动跟踪；绝对磁北误差、全姿态精度、系统级 CoreLocation 航向、长时稳定/耗电，以及加入传感器服务后 Wi-Fi、蓝牙、关机、Android 路径的再次回归均未测量。cal19 常量按 Bergamota-fix 原样移植，不能据此宣称已经精确校准。需要回退时，在 TWRP 中运行 `python local/scripts/install_compass_fix.py restore`，脚本会校验固定摘要后写回旧已验收 boot。

## 摄像头进展（2026-12-19，硬件识别 + RAM TPG，未实现 Camera.app）

继续此前的摄像头实验时，按 Bergamota-fix 的 3075 引脚表修正了一个关键映射：GPIO75（`camera_viodd_ldo` 使能）属于 TLMM **EAST 0x03500000**，此前走 NORTH 的写入会令手机复位。修正后 RAM 诊断不再复位：

- 仅 VIO 的旧 `stage=2` 路径在 I2C 地址 0x50 收到 NACK（end result=5），说明单独 VIO 不够；保留为负例。
- 完整主摄上电路径的 `stage=3` 经 L22 查询/投票、VANA/CUSTOM/VIO/VDIG、PM8998 GPIO11、复位及 24 MHz MCLK0 后，EEPROM 0x50 应答；读取 64 字节得到指纹 `0x35da2790`，IMX363 在地址 0x1a 返回芯片 ID `0x0363`，恢复流程 result=0，无捕获到的 panic。
- 该结果来自一次 `fastboot boot` 的内存诊断，**没有写入 boot**；当前持久启动仍是已验收的指南针镜像。源码、测试和限制见 [摄像头说明](source/fixes/camera/README.md) 与 `local/runs/20261219-camera-fix/report.json`。

这只是摄像头硬件第一步：真实 sensor RAW 取帧、ISP、用户态取景接口、三摄和照片保存当时均尚未实现，iOS Camera.app 仍不能作为已支持功能宣称。

同日后续已在当前 XNU 加入 `mi8_camera_stage=4` RAM 诊断：为摄像头取私有 app-SMMU context bank、把 6 条 IFE 流精确匹配到该 bank，并只把 1.2 MiB 帧缓冲的 300 个 4 KiB 页映射到 `0x40000000` 起的 32 位 IOVA 窗口。它先检查 SMMU 全局状态/槽位冲突，再按 Bergamota 的 Mi 8 常量启动四个 leaf RCG、七个 branch、CSID0 RDI0 RAW8 彩条 TPG 和 IFE0 写主控。阶段额外修复了 16 KiB 内核页的 MMIO 对齐回收问题；主机模型覆盖 18 个成功/故障/回滚场景（含真实冷启动的 CBAR 和 FAULT-S2CR 粘性），原 90 个识别资源故障场景和 129 个模式用例仍通过。

v2 内核随后完成三次 RAM 运行：同 XNULOADER 加载器热态（bank 40，`BUF_DONE` 43.9 ms）及重启进入普通 fastboot 后的两次冷启动 `fastboot boot`（bank 42，45.8 ms、45.4 ms）。三次 VFE0/CSID0 复位都应答，槽 0 的 307,200 字节全部由 `0xa5` 变为彩条（FNV-1a `0x2cc819c5`），其余 3 槽未改；CSID RDI0 status `0x1ff8`，SMMU 上下文只有 `FSR=0x400` 格式字段且无翻译故障。时钟恢复 `yes`，SMR 先失效、`SCTLR.M=0`、路由不可用（`routes_inert=yes`）；超管拒绝 CBAR 恢复及原 `0x200ff` FAULT S2CR 恢复，故 `exact_restore=no`，bank/路由在重启前保持惰性占用。热态运行约 80 s 后有序 `oem stop` 并返回加载器；首次冷启动在阶段后仅 5 s 就过早请求停止，返回路径未及时结束被记为 `hung`（无 panic，TPG 已成功清理），随后等待约 90 s 的冷启动复测返回 `returned 1386251 0`、无 panic。没有写任何分区或 boot。真实 IMX363 mode/RAW、ISP、三摄、用户态取景和保存仍未实现，Camera.app 仍不可用。证据与限制见 `local/runs/20261219-camera-ife-tpg/report.json` 和 [摄像头说明](source/fixes/camera/README.md)。

随后完成的 `mi8_camera_stage=5` 在冷启动 RAM 中通过 CSIPHY0/CSID0/IFE0 取得真实 IMX363 mode 2 1920×1080 RAW10 一帧：PLL2/PLL3 锁定，CSIPHY0 0x10000000，ID 0x0363，原厂 100 条 mode 2 序列全部 ACK，帧长 0x099c、曝光 0x04be；SMMU 只有 `FSR=0x400`，2,591,986/2,592,000 字节改写、guard 未变，`raw result=0 frame_done=1`、`stage=5 end result=0`。时钟恢复、路由惰性化，加载器返回 `returned 1391060 0`，无 panic。较早同型冷启动也获得真实帧但像素统计不同；先前一次因构建时路径错误未嵌 sequence，门禁安全退出。当前仍是**单次取帧**：连续流、AE/AF、软件 ISP、provider、Camera.app 预览与保存均未实现；未写分区，手机已退出 XNULOADER并回到普通 fastboot。记录见 `local/runs/20261219-camera-raw/report.json`。

`mi8_camera_stage=6` 已把该路径扩展为三缓冲连续 RAM 诊断：60/60 帧、三槽均收到完整帧（改写字节约 2.588M，guard 全 0，FNV 各不相同），59 个间隔 32.660–33.915 ms、总 1.963 s（约 30 fps），SMMU 只有 `FSR=0x400`，加载器返回 `returned 1219670 0`，无 panic。每帧 done 后 WM0 地址轮换到下一槽。它仍是固定长度内核诊断，不是 `/dev/redwood-camera` 设备；AE/AWB/AF、软件 ISP 的 Mi 8 构建、provider 注入和 Camera.app 尚未完成。当前 root 的 `libredwood-media.dylib` 虽含 ISP/FigCapture 符号，但属于 POCO X5 Pro，不能宣称已为 Mi 8 接通。更新后的记录见 `local/runs/20261219-camera-raw/report.json`。
