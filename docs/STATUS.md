# Mi 8（dipper）功能状态

更新：2026-12-23。目标为本机 iOS 16.5/20F66 与 Android 双启动。按 [ios-sunfish](https://github.com/Yofuness/ios-sunfish) 的功能索引模式维护。2026-12-23 机主确认录音和定位已在实机实际验证。**同日机主报告测试用小米 8 的 USB 接口已损坏，无法继续连接电脑；所有依赖 USB 的实机验证暂停，等待硬件修复。**

状态：✅ 可用（已验证指定范围）、🟡 部分可用、❌ 故障待解决、⬜ 未开始。验证级别区分实机、历史实机、主机与待验证；各功能文档记录阶段、源码、测试证据、失败尝试和剩余问题。RAM 测试与正式 boot 安装的证据分别记录。

## 功能索引

| 功能 | 状态 | 最近证据 | 结果及主要未解决事项 |
| --- | --- | --- | --- |
| [双启动与 UEFI](features/boot.md) | 🟡 partial | 2026-12-22 device-tested | gps27 首轮 DXE 异常，重启后同镜像进入系统。偶发原因待查，未改正式安装。 |
| [CPU / DDR / 温控](features/cpu.md) | 🟡 | 11-19 上游历史实机 | 动态 governor 有历史验证；新版性能、温控和耗电待测 |
| [存储 / APFS / UFS](features/storage.md) | 🟡 | 12-21 实机 RAM | 约 12 GiB 可写 APFS；4096 字节跨启动读回通过；UFS 故障恢复、断电与完整容量迁移待测 |
| [显示与菜单](features/display.md) | 🟡 | 12-21 / 11 月实机 | 原生分辨率、菜单 UI、地图闪烁和黑屏修正；长时、亮度及其他分辨率待测 |
| [触屏与按键](features/touch.md) | 🟡 | 11-14 历史实机 | FTM5 菜单触摸及返回通过；新版 iOS 多指和长期回归待测 |
| [震动、电筒、电量及其他外设](features/peripherals.md) | 🟡 | 12-20 实机；11-19 上游历史实机 | 电筒、震动、音量键及电量有历史证据；新版及快门闪光待验 |
| [关机、充电、时钟](features/power.md) | 🟡 | 12-21 / 12-19 实机 | RAM 关机返回 XNULOADER，历史菜单物理关机/充电可用；RTC 和新联合版电源回归待测 |
| [Wi-Fi](features/wifi.md) | 🟡 partial | 2026-12-22 device-tested | 同内核重试 CCMP/TKIP 握手通过，已取得 IPv4，HTTP 200。上次加入失败原因未明。 |
| [蓝牙](features/bluetooth.md) | 🟡 | 12-19 历史实机 | 搜索、配对及历史 R4-BT5 耳机声音和名称；新联合版及通话回归待测 |
| [音频与麦克风](features/audio.md) | 🟡 | 12-23 机主实机确认录音 | 机主确认录音已实际验证；扬声器、音量、历史蓝牙媒体音频已有证据；听筒、全双工通话、蓝牙麦克风及长时录音待测 |
| [运动传感器与指南针](features/compass.md) | 🟡 | 12-22 实机 RAM | v3 修复私有校准状态，机主确认有定位时度数恢复，IB 拆分联合版复验正常；绝对方向精度待测 |
| [Wi-Fi 定位 / GNSS / CoreLocation](features/gnss.md) | ✅ | 12-23 机主实机确认定位 | 机主确认定位已在实机实际验证；原版定位服务入口、beaconDB 12 AP 查询/HTTP 200 与 IP fallback 回调已有记录；定位来源/精度日志、BSSID 定位及关闭精确位置回归待补 |
| [摄像头](features/camera.md) | 🟡 | 12-21 实机 RAM | 前后摄预览、4032×3024 照片、约 0.66–0.73 s 快速 AF；长焦、闪光、视频、跨重启回归待验 |
| [Adreno GPU](features/gpu.md) | 🟡 | 12-22 实机 RAM / 主机 | v3 再次超时，确认 IB 20 位硬件上限；安全拆分主机测试通过，RAM 启动持续提交至 18240，无采样超时；实际超长 IB 待触发 |
| [Metal / 地图](features/metal.md) | 🟡 partial | 2026-12-22 device-tested | CA 合成实机画面正常，系统直扫 2099/2100，地图操作区间未新增回退。其他应用和长测待验。 |
| [WebGL / Safari](features/webgl.md) | ❌ | 12-22 实机 RAM | WebKit GPU 实机注册 HakiosMetalDevice 成功，ANGLE 诊断版实机仍报 0x9242；USB 重连异常，本机状态页已构建并通过主机测试，待部署 |
| [视频播放与硬件解码](features/video.md) | ⬜ | 上游观察；待完整验证 | 无本项目连续播放、硬件解码验收 |
| [CarPlay / P2P](features/carplay.md) | ❌ | 12-21 实机 RAM / 主机 | CarPlay 提示无响应，wifip2pd exit(1)，P2P 能力缺失；新候选未运行 |
| [应用、照片与设置](features/apps.md) | 🟡 | 12-21 实机 RAM | 两个历史 IPA 基本启动，原版定位入口实机确认正常及照片可见；设备名称、登录、推送、完整应用回归待验 |
| [USB 调试与管理](features/usb.md) | partial | 2026-12-22 device-tested | USB 0 可取日志，USB 2 已移除。USB 3 枚举 05AC:12A8，Apple 服务发现设备，62078 已返回 QueryType 并可读版本、名称；正式配对、信任弹窗及已配对会话待验证 |
| [USB PD 充电](features/usb.md) | partial | 2026-12-22 host-tested | 已移除实验代码并核验内核无 mi8pd，保留历史采集记录。普通充电待回归 |
| [蜂窝网络和电话](features/cellular.md) | ⬜ | 待验证 | 电话、短信、移动数据未实现完整链路 |

## 联合集成与发布边界

- 2026-12-19 正式安装及指南针候选有 boot 回读、重启的实机证据。2026-12-20 至 21 的相机、GNSS、原生 Metal/GLES、CarPlay 结果主要来自独立 RAM 载荷，其中部分使用已存在的可写 APFS。最新联合镜像未进行正式安装。
- 2026-12-21 联合构建主机 fixture 覆盖 heading、camera 资源/TPG/mode、BCM 链路、GENI SPI、UFS guard 及 radio overlay；不同候选仍存在各自待验证项。构建流程和实验开关见 [MI8-INTEGRATION](MI8-INTEGRATION.md)。
- 公开外部字体组件已通过主机回归，未重新刷机；v0.1.0 Release 未替换。通用 profile、其他分辨率/机型与全新组合脚本端到端待验证。见 [VALIDATION](VALIDATION.md)、[PORTING](PORTING.md)、[BUILD](BUILD.md)。
- 本索引基于当前仓库、已有源码说明和本地运行报告（`local/runs/<id>/report.json`）；历史详细记录保留于对应功能文档及 [HISTORY](HISTORY.md)、[UPDATES-2026-11-14](UPDATES-2026-11-14.md)。最新运行见 `20261222-location-ibsplit`。
