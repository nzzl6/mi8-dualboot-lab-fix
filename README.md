# Mi 8 Dualboot Lab Fix

> **硬件状态提示（2026-12-23）：用于开发的小米 8 USB 接口已损坏，目前无法连接电脑，依赖 USB 的实机验证（包括 USB 3 载荷测试、配对、正式写入回读及后续调试）无法继续，相关工作暂停，需先修复硬件。** 本页以下的构建成果、状态和复刻步骤保留为损坏前的记录；尚未通过实机验证的项目仍标记为待验证。

小米 8（`dipper`，Snapdragon 845）的 Android / iOS 16.5（`20F66`）双启动与硬件移植实验整理仓。它保留公开的菜单、UEFI 和上游 `dipper-xnu` 路径，同时把本机在传感器、相机、Wi‑Fi、原生 Metal、存储、电源和 USB 上做过的改动整理成可审阅的源码、构建入口和实机报告。

[English overview](README.en.md)

<p align="center">
  <img src="assets/previews/approved-final.png" alt="小米 8 双系统引导界面" width="500">
  <br>
  <sub>小米 8 · 双系统引导界面 · 上游定稿布局</sub>
</p>

## 项目目的

- 保留 Android 可恢复、可回退的双启动方案；只有验证过的硬件路径才进入候选。
- 在小米 8 上继续推进 iOS 16.5 的 XNU/驱动和用户态适配：触屏、显示、Adreno 630、Wi‑Fi/蓝牙、指南针与定位、相机、音频、电源及存储。
- 把“能启动”、真正可用的功能和未解决的问题分开记录。每个结果都对应源码路径、构建命令、主机测试或 RAM/正式安装证据。
- 为其他机型提供可借鉴的分层适配方法和 AI agent 复刻流程，而不是宣称一套通用刷机包。

这是一个仍在进行的研究工程，不是一键 iOS 安装器，也不是适合日常使用的系统发行版。当前证据只针对 `dipper` 8 GB / 128 GB 这一配置；其他机型、全新电脑上的端到端重装和其他存储布局没有验收。

## 上游贡献与来源

本仓库的大部分系统移植能力来自以下上游项目。这里的工作是固定版本、针对 `dipper` 集成并做增量修复；新增补丁以本仓库源码和文档保存，不表示都已经合并回上游。

| 上游 | 在本项目中的作用 |
| --- | --- |
| [Hercules-Zhaoziyi/mi8-dualboot-lab](https://github.com/Hercules-Zhaoziyi/mi8-dualboot-lab) | 双启动菜单、SimpleInit/LVGL 界面、EFI/FFS 组件、安装器和公开文档的基础；菜单来源提交 `9dfb6f9`。 |
| [youzjuzi/dipper-xnu](https://github.com/youzjuzi/dipper-xnu) | 小米 8 的 XNU `8796.121.2` / Darwin `22.5.0`、iOS 16.5 驱动、`xnuloader`、用户态和平台 UEFI 的固定参考；见 `UPSTREAM_SOURCES.json` 的 `5fcd752`。它本身基于 OOSEX GANG 的 HackiOS。 |
| [oosexgang/hakios-xnu-kernel](https://github.com/oosexgang/hakios-xnu-kernel)、[hakios-metal](https://github.com/oosexgang/hakios-metal)、[UniXNU/NativeMetal](https://github.com/UniXNU/NativeMetal) | HackiOS 内核/用户态基础，以及原生 Metal → AIR/Mesa → Adreno PM4 的编译器和驱动路线。 |
| [xiongnemo/hakios-alioth](https://github.com/xiongnemo/hakios-alioth) | iOS 16.5 的 Alioth 内核/用户态参考：相机 provider 与软件 ISP、显示图层与直扫、GPU/IB、USB usbmux/Lockdown 等移植来源。 |
| [Yofuness/ios-sunfish](https://github.com/Yofuness/ios-sunfish) | WebGL → ANGLE → Metal 的诊断参考；只有对照证据，Safari WebGL 目前仍未打通。 |
| edk2-porting/edk2-sdm845、TianoCore edk2/edk2-platforms、BigfootACA/simple-init | SDM845 UEFI、引导集成和菜单框架；固定提交见 `UPSTREAM_SOURCES.json`。 |
| 其他 | Linux/LineageOS 与 Mesa/freedreno 的驱动参考，TeamWin/TWRP 恢复环境，`GiaSen/Bergamota` 的 Mi 8 摄像头寄存器表和指南针 cal19 经验，以及 `DCMMC/ios-linuxkit` 的 GNSS ELF 运行环境。 |

更细的来源、提交和许可证见 [source/fixes/PROVENANCE.md](source/fixes/PROVENANCE.md)、[UPSTREAM_SOURCES.json](UPSTREAM_SOURCES.json)、[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) 和 [LICENSE.md](LICENSE.md)。`source/dipper-xnu/` 保留上游自己的 README、状态和许可证说明；不要用本页替代它们。

## 处理成果

截至 2026-12-23（含机主当日实测确认），按[功能状态索引](docs/STATUS.md)：

| 功能 | 状态 | 已确认的结果 | 主要缺口 |
| --- | --- | --- | --- |
| 双启动、UEFI、`xnuloader` | 🟡 部分可用，实机 | 菜单/自动选择、Android 交接与 iOS 进入有历史正式安装和回读证据；RAM 阶段可多次进入 SpringBoard 和可写 APFS | 最新联合镜像未正式写入；个别 RAM 启动的 DXE 异常原因待查；正式安装和冷启动回归待补 |
| 触屏、显示与按键 | 🟡 部分可用，实机 | 菜单触控、全屏 FTS 触摸、按键、亮度、手电、震动、电量/音量键有不同阶段实测 | 最新联合版多指、边缘和长期回归；部分外设仍需逐项确认 |
| Adreno GPU / 原生 Metal / 地图 | 🟡 部分可用，实机 RAM | Metal → Adreno 630 可运行；Maps 显示、拖动、缩放和重复退出正常；拆分超过 20 位上限的 IB，独立回退三缓冲解决闪烁 | 其他应用和长期压力；WebGL/Safari 仍失败（`0x9242`）；完整 GPU 恢复未完成 |
| 相机 | 🟡 部分可用，实机 RAM | 前后摄预览、4032×3024 拍照并进“照片”、约 0.66–0.73 秒快速 AF、前摄方向修正；软件 ISP 预览曾达约 20.9 fps | 长焦成片、闪光 On/Auto、视频录制、跨重启回归；最新联合候选需重新做交互验收 |
| 运动传感器、指南针 | 🟡 部分可用，实机 RAM | SLPI/FastRPC/IOHID 加速度与磁力计、cal19 校准、磁偏角/WMM2025 真北转换；修复 iOS 16.5 Compass 度数标签，机主确认有定位时转动更新 | 绝对方向误差、不同姿态/磁环境、系统级 CoreLocation heading、耗电；最新校准只在本机 RAM 候选 |
| Wi‑Fi | 🟡 部分可用，实机 | WPA2‑Personal/AES‑CCMP 关联并访问网页；混合 WPA/WPA2 的 CCMP 单播 + TKIP 组播通过；取得 IPv4、HTTP 200 | WPA3 SAE、PMF、企业认证、WEP 实机加入、纯 WPA1/TKIP、P2P/AWDL、长期稳定和吞吐；曾有一次未复现的加入失败 |
| 蓝牙 | 🟡 部分可用，历史实机 | 扫描、配对、连接及 R4‑BT5 的耳机媒体声音、设备名有历史证据 | 最新联合版重新回归、重连稳定性、麦克风/通话；是否跨重启保留配对 |
| GNSS / 定位 / CoreLocation | ✅ 定位可用，机主实机确认 | **机主 2026-12-23 确认定位已在实机验证**；原版定位服务入口、beaconDB 查询 12 个 AP/HTTP 200 和指南针 IP 粗略定位回调已有记录；GPS 优先/回退逻辑经主机测试 | 定位来源（卫星/网络）与精度数据未细分归档；BSSID 定位、高精度/关闭“精确位置”后的行为和正式镜像集成待补 |
| 音频、麦克风、录音 | 🟡 部分可用，机主实机确认录音 | **机主 2026-12-23 确认录音已在实机验证**；扬声器播放、音量、历史蓝牙媒体音频已有证据；麦克风 capture overlay 和 GLINK/SMMU 路径已并入固定构建 | 全双工通话、听筒、蓝牙麦克风/通话、录音音质/长时/多场景和正式镜像回归待测 |
| 存储、APFS、电源 | 🟡 部分可用，实机 | 约 12 GiB 可写 APFS；4096 字节跨启动读回；RAM 关机返回 `xnuloader`；RTC/时间刷新与 APFS FIFO 验证 | UFS 错误恢复、断电/并发/长期数据完整性、完整容量迁移、睡眠唤醒和长时充电 |
| 应用、照片与设置 | 🟡 部分可用，实机 | 测试 IPA 基本启动并跨重启保留，原版 Settings/照片可见，Camera 与 Compass 有实际交互 | 登录、推送、音视频应用、完整照片库一致性和全部应用回归；不宣称 App Store/FairPlay 类服务可用 |
| USB 调试与 Apple 管理通道 | 🟡 部分可用，实机 RAM | `05AC:12A8` 枚举；Apple 服务发现设备；62078 返回 `lockdownd` `QueryType`，系统版本和名称可读 | 还没有“信任此电脑”或正式配对；爱思助手未连接。内核桥对照已通过，下一候选用用户态 mux + TCP peer 身份修正，尚未实机复测 |
| WebGL / Safari GPU、CarPlay、蜂窝、视频/录像 | ❌ 或 ⬜ | 已有诊断；普通网页曾通过 Wi‑Fi 访问 | WebGL/Safari GPU、CarPlay/P2P、蜂窝通话/数据、视频硬解和相机录像未完成或未验证 |

更完整的历史、失败尝试和数字见各功能的[文档](docs/features/)和[验证记录](docs/VALIDATION.md)。机主 2026-12-23 的补充确认取代此前“录音待测”和“定位/有效 fix 待验收”的表述；其未给出的定位来源、精度和原始日志仍不代填。

### 相对上游的主要增量

- **启动与存储**：从固定的 iOS 16.5 路线重建内核/root/loader，保留原 Android 引导；实现并回读了约 12 GiB 可写 APFS、跨启动 4 KiB 写读检查、RAM 关机回 `xnuloader`、RTC/时间刷新和构建 epoch 刷新。
- **指南针**：把 SLPI/FastRPC/IOHID 观测桥并入最终内核路线，加入 cal19 姿态补偿、WMM2025 磁偏角和定位联动，修复 iOS 16.5 Compass 的私有校准状态/度数标签。
- **相机**：从主摄 ID、EEPROM 和 RAW10 取帧推进到前后摄预览、软件 ISP、自动对焦、4032×3024 still 和 Photos 可见；定位闪光流程缺口并修正缩略图 hook、方向及 AF 时序。
- **原生 Metal / GPU**：增加 4× 深度/模板附件、图层继承与预乘 alpha 合成、超过硬件 20 位 `IB_SIZE` 上限的 PM4 拆包、退出时客户端 fence/缓冲回收、直扫池与独立回退三缓冲；Maps 的闪烁、拖动黑屏和重复退出问题依次修复。
- **无线与定位**：修复 WPA2/混合模式 TKIP/CCMP 路径、DT2 后的 Wi‑Fi 开关/流量回归；加入 root-only Wi‑Fi 扫描 overlay、beaconDB 粗略定位、GPS 优先/过期回退和原生隐私控制器入口。
- **音频、USB 与电源**：保留扬声器/蓝牙音频路线及关机修复；做 USB DWC3 设备模式、SMMU/DMA、Apple 描述符与 usbmux 桥接，取得 62078 响应和设备信息读取；PD 策略只完成主机测试，不宣称已充电协商。

## 复刻流程

先明确目标：**只构建公开菜单组件**、**在已有 Mi8Build 环境中重现 RAM 实验载荷**、**把完整 iOS 双系统装到自己的手机**是三条不同的路线。前两条不需要碰手机分区；最后一条需要完成备份、布局、写入和回退方案。

### A. 只构建公开 UI / Android 交接组件（可在干净的主机环境完成）

适用于 Windows 11 + WSL Ubuntu，需要 GCC/AArch64 交叉工具链、Clang、Python、edk2 BaseTools 等；软件包示例见 [docs/BUILD.md](docs/BUILD.md)。

```bash
python tools/prepare_sources.py --dest local/edk2-sdm845
bash tools/build_ui_components.sh
python tools/package_components.py --workspace local/build-ui/workspace --out dist/ui

# 有本机同款字体时运行真实 LVGL/FreeType/SVG 回归
python tools/run_host_tests.py --simple-init source/simple-init \
  --local-fonts local/fonts --out local/tests
```

`dist/ui/` 是 EFI/FFS 组件与校验清单，不是可直接写入手机 `boot` 的镜像。完整集成说明见 [docs/INSTALL.md](docs/INSTALL.md)，同款字体资源见 [docs/FONTS.md](docs/FONTS.md)，跨机型适配见 [docs/PORTING.md](docs/PORTING.md)。公开 Release 只代表这条上游 UI 路线；它不包含本页列出的全部实验改动。

### B. 在已有 Mi8Build 环境中重现 RAM 实验载荷（本仓库近期工作的主要路线）

这条路线要求已经准备好私有材料：匹配的 Theos 与 iPhoneOS 16.5 SDK、固定版本的 `dipper-xnu` 工作树、iOS 16.5 系统/root 输入、从自己的手机提取的固件、相机 provider 输入，以及 `local/runs/` 之间固定下来的构建依赖。**仅克隆本仓库不能凭空得到这些文件。**

在已注册的 Mi8Build WSL 中，从仓库根目录执行：

```bash
# 指向已准备好的 dipper-xnu 工作树；默认使用 $HOME/dipper-xnu
export DIPPER_PROJECT_ROOT=/path/to/prepared/dipper-xnu

# 每次使用新的 run id；脚本只构建，不连接手机
bash wsl/build-mi8-integration.sh my-run-id
```

脚本会运行主机 fixture，构建内核、指南针适配器、相机库、原生 Metal 插件及 GNSS 管线，并在 `local/runs/my-run-id/` 生成 `integrated.bin`、`manifest.json` 和日志。常用开关包括：

- `MI8_NETWORK_LOCATION=0`：不启用 Wi‑Fi 粗略定位，做纯 GNSS 对照。
- `MI8_NATIVE_METAL=0`：去掉原生 Metal；默认启用。
- `MI8_APFS_TEST=1`：嵌入一次性 APFS 标记，必须用同一载荷连续启动两次验证。
- `MI8_USB_MODE=3`（或 `MI8_USB_PROBE=1`）：构建 USB Apple 模式/探测载荷；USB 3 需要 `res/hakios-alioth` 及 USB 专用的 EFI 包装器。
- `MI8_WEBGL_PROBE=1`、`MI8_LOCATION_TEST=1`、`MI8_WEP=1` 等：诊断性更强的实验开关，使用前阅读 [docs/MI8-INTEGRATION.md](docs/MI8-INTEGRATION.md)。

构建完成后：

1. 查看 `local/runs/my-run-id/manifest.json` 和各构建日志，核对退出码与输入哈希。
2. 若使用了旧的、自带固定 epoch 的载荷，先运行 `python3 tools/mi8-refresh-epoch.py local/runs/my-run-id`，并使用它新生成的摘要匹配的文件；当前打包脚本会处理构建时刻。APFS 两次探测必须使用同一份载荷。
3. 确认手机是 `dipper`、已保存原 `boot`/GPT/重要数据，并准备好已核验的 RAM 包装器（或从固定上游重新构建 loader/UEFI）。RAM 测试只使用 `fastboot boot <loader/wrapper>`，**不要在这一步 `fastboot flash`**。
4. 等待重新枚举为 `xnuloader`，确认产品名和空闲状态后，再 `stage` 本次 `integrated.bin` 并执行 `oem run`。命令示例和阶段判定见 [docs/MI8-INTEGRATION.md](docs/MI8-INTEGRATION.md)、[USB 记录](docs/features/usb.md)和各次 `local/runs/*/report.json`。
5. 实机观察用屏幕、触控、应用、`oem log`/持久日志和 `report.json`；不要只凭 `fastboot OKAY` 判断启动成功。异常后完整重启，并保留当轮日志和哈希。

主机侧探测工具（同样只读或显式请求配对，不直接处理密钥文件）：

```bash
python tools/mi8_apple_check.py          # 让 Windows Apple 服务列出设备并只读查询 62078
python tools/mi8_apple_session.py        # 默认只读检查是否已配对并可开 session
python tools/mi8_apple_session.py --pair --wait 30 --pair-wait 180
# --pair 由 Apple 服务发起正式 Pair；需要在手机屏幕上由人点“信任”
```

### C. 完整 iOS 16.5 + Android 双启动：从零到正式安装

完整流程（固定上游、SDK/IPSW、TWRP 备份、分区布局、内核/用户态/loader、RAM 验证、写入回读）见：

- [docs/FROM-ZERO.md](docs/FROM-ZERO.md)：按阶段列出材料、命令、设备检查、备份、构建与安装；该文档固定的是上游版本 `f7cd0f0`，按它自带的校验清单执行。
- [docs/IOS-REPRODUCTION.md](docs/IOS-REPRODUCTION.md)：说明菜单工程与 `dipper-xnu` 的衔接、loader/kernel/写入器的布局同步、RAM 验证和持久写入。
- [docs/INSTALL.md](docs/INSTALL.md)：文件类型、备份、FDF/固件集成、临时验证、正式写入和回退。
- [docs/AGENT-REPRODUCTION.md](docs/AGENT-REPRODUCTION.md)：交给 AI agent 时的阶段状态机与每阶段证据要求（discover → backup → sources → layout → build → ram-boot → persist → install → acceptance）。

最低安全顺序：**备份并校验 → 在 RAM 中验证完整组合 → 确认候选、回退文件和分区容量 → 仅在获得明确授权后只写目标分区 → 全长回读并比较 → 重启回归**。本项目不自动解锁、重新分区、格式化或绕过设备校验；不要在本机之外复用小米 8 的 LBA、GPT GUID、物理地址、固件、校准数据或备份。

## 目录结构

| 路径 | 内容 |
| --- | --- |
| `source/simple-init/`、`source/device-adapters/`、`source/edk2-integration/` | 双启动菜单、Android 交接、UEFI 集成源码 |
| `source/dipper-xnu/` | 固定上游 `dipper-xnu` 的快照、补丁/构建文档和基准 |
| `source/fixes/` | 本仓库的增量修复：`compass/`、`motion/`、`camera/`、`radio/`、`gnss/`、`metal/`、`audio/`、`storage/`、`apfs/`、`usb/`、`webgl/`、`shutdown.py` |
| `wsl/` | 在 Mi8Build 中准备源码、构建内核/库/载荷的脚本 |
| `tools/` | 主机测试、打包、时间刷新、UI 资源准备及 Apple 通知/配对探针 |
| `docs/` | 总流程、安装、构建、验证和 `docs/features/` 分功能记录 |
| `tests/`、`installer/`、`profiles/` | 主机回归、Windows 安装维护开发预览、跨机型配置与报告模板 |
| `local/`（Git 忽略） | 私人输入、备份、实验载荷、原始日志和逐轮报告；不得提交设备标识或专有文件 |
| `README-FIX.md` | 截至 2026-12-19 的早期重建记录；当前状态以 `docs/STATUS.md` 和本页为准 |

## 验证与发布边界

- **证据分级**：“主机测试”只证明编译/模拟；`device-tested` 是 RAM 启动实测；正式安装还需写入前后的哈希回读和重启复核。三者不能互相替代。
- **本轮联合模组**：2026-12-20 之后的大多数相机、GNSS、原生 Metal、WebGL、USB 结果来自 RAM 载荷或独立实验，不等于已写入正式镜像。12 月 19 日的指南针等候选有过正式 `boot` 写入、回读和重启确认；最新联合版本没有。
- **未完成项**：WebGL/Safari GPU、CarPlay/P2P、蜂窝电话、视频硬解/录像、全双工通话、稳定长时间 GPU/电源回归和 USB 正式配对。详见 [docs/features/usb.md](docs/features/usb.md) 与各功能文档。
- **公开范围**：本仓库不包含完整 `boot.img`、XNU 内核二进制、IPSW、Apple 系统库、root/cryptex、第三方 IPA、原机固件、设备备份、私钥或用户日志。[上游公开 Release](https://github.com/Hercules-Zhaoziyi/mi8-dualboot-lab/releases) 的 EFI/FFS 是集成组件，不能直接刷入 `boot`；同款字体由使用者在本机生成 RAW FFS，见 [docs/FONTS.md](docs/FONTS.md)。
- **许可**：各组件保留原许可证：本项目原创文档/独立工具 MIT，SimpleInit/LVGL 等按其 LGPL/第三方条款，edk2 相关按其 BSD 家族条款，上游内核代码按其 APSL/HackiOS 等原声明。完整列表见 [LICENSE.md](LICENSE.md)、[LICENSES/](LICENSES/) 和 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

## 继续阅读

| 想了解 | 打开 |
| --- | --- |
| 当前能做/不能做和证据日期 | [功能状态 docs/STATUS.md](docs/STATUS.md) |
| 安装、备份和回退 | [docs/INSTALL.md](docs/INSTALL.md) |
| 构建 UI 或联合实验载荷 | [docs/BUILD.md](docs/BUILD.md)、[docs/MI8-INTEGRATION.md](docs/MI8-INTEGRATION.md) |
| 从零复刻完整系统 | [docs/FROM-ZERO.md](docs/FROM-ZERO.md)、[docs/IOS-REPRODUCTION.md](docs/IOS-REPRODUCTION.md) |
| 验证记录与限制 | [docs/VALIDATION.md](docs/VALIDATION.md) |
| 失败尝试和开发过程 | [docs/HISTORY.md](docs/HISTORY.md)、[README-FIX.md](README-FIX.md) |
| 分功能细节 | [docs/features/](docs/features/) |
| 给 AI agent 的任务入口 | [AGENTS.md](AGENTS.md)、[docs/AGENT-REPRODUCTION.md](docs/AGENT-REPRODUCTION.md) |
| Windows 安装维护开发预览 | [installer/README.md](installer/README.md) |

维护者署名（上游界面项目）：小红书「十七号旅客」　酷安 `@BH8GQV`。本项目与 Apple、小米、Qualcomm、酷安或小红书不存在官方隶属关系；所有商标和第三方材料归各自权利人。
