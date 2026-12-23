# GNSS、定位服务与 CoreLocation

截至 2026-12-23。**定位已实机验证（机主确认）；GNSS 传输与网络粗略定位发布有实机记录，来源与精度细节待补。**

## Wi-Fi 低精度定位与 GPS 优先（2026-12-21）

- 经机主确认，使用 beaconDB 与原生 iOS 每 App 的“精确位置”授权。联合构建默认启用 Wi-Fi 定位；MI8_NETWORK_LOCATION=0 可用于纯 GNSS 对照。仅在系统定位服务开启、en0 连接时请求 beaconDB。
- 根权限扫描接口读取最近 AP 的 BSSID、RSSI、年龄，过滤本地/组播地址、失效记录和 _nomap。AP 不足时在空闲 station 队列安排被动扫描，并允许 IP 粗略定位；Wi-Fi 精度下限 250 m，IP 下限 50 km，保留服务返回的大误差。
- 同一个位置发布会话接收匹配 GGA/RMC 的有效 GNSS fix。5 秒内的 GPS 优先于网络定位；丢失 GPS 后立即选用 100 秒内仍有效的 Wi-Fi 估计，过期则等待新网络结果。关闭定位服务清除缓存、取消网络查询及停止发布；Wi-Fi 离线使网络结果失效，GPS 仍可独立工作。GNSS 桥暂时无法连接共享发布进程时等待后续 fix，避免重复开启模拟会话。
- 原生 locationd 负责每个 App 的精确或降低精度授权；共享发布进程无法直接观察每个 App 的选择。本次保留系统授权链路，尚未真机确认模拟位置会话在关闭 App 精确位置时是否按系统策略降精度，也未实现在同一时刻向不同 App 强制分发不同物理定位来源。
- 位置优先级、超时、Wi-Fi 离线和定位关闭等主机 C 测试通过；Wi-Fi overlay 在本地内核源快照应用检查通过，Python 与 Bash 语法检查通过。Mi8Build 位于本机 Windows 的授权用户 WSL 环境中，直接进入 WSL 完成了全套主机 fixture、内核、iOS GNSS 及观察器编译签名。联合 XNUP 载荷为 42,268,360 字节，五个区段摘要一致。
- 实机 RAM 加载成功，SpringBoard 启动并挂载原可写 APFS。beaconDB 查询 12 个 AP、HTTP 200；此次数据库返回 IP fallback（误差 50 km），共享进程发布网络位置。指南针观察器获得实际定位回调（age=0.0、accuracy=50000、precise=1、simulated=1）；此前出现过 age=55.2、accuracy=35、simulated=0 的旧系统位置，未作为本次卫星 fix 证据。GNSS 早期至 epoch 70 的 GGA quality=0。未写 boot 或调整 GPT。真实基于 BSSID 的位置、App 精确位置关闭后的降精度及高精度卫星定位仍待验收。
- 机主反馈隐私与安全性顶部定位入口没有原厂图标且标题异常。本机 iOS 16.5 原厂符号确认 PUIPrivacyController 有 `_cachedLocationServicesAvailableValue`、`refreshLocationServicesAvailable`、`updateLocationServicesVisibility`；改为仅在原生控制器恢复位置可用性并调用自身可见性逻辑，移除手动插入 specifier 的路径，原厂控制器继续管理图标、位置开关和 App 授权。2026-12-22 IB 拆分联合版 RAM 实测，机主确认原版图标及定位服务入口均正常。
- 2026-12-23：**机主确认定位已在实机实际验证。** 此前“有效 fix 待验收”指仓库尚未归档可核对的卫星 fix/精度日志，不代表定位不可用；现以机主确认记录定位可用。机主未细分此次定位来自卫星 GNSS 还是网络辅助，也没有附坐标、精度或原始日志，这些细节不作为已观察事实。

启用诊断构建 MI8_LOCATION_TEST=1，Compass 观察器记录原生精确位置授权、回调年龄及误差；详细验收见 [集成说明](../MI8-INTEGRATION.md)。本地报告：20261221-location-policy、20261221-location-integrated。Apple 的 [精确位置授权 API](https://developer.apple.com/documentation/corelocation/cllocationmanager/accuracyauthorization) 由系统控制。

- 2026-12-20：原厂 BCM47755 的 Android ELF 依赖闭包、ARM64 ios-linuxkit 运行程序、Darwin NMEA 桥构建完成。GENI FIFO、BCM SSI 链路主机测试通过；SPI 固件 0x101 实机读取通过，串行时钟和 FORCE_DEFAULT 寄存器写入曾导致挂起。后续 SPI 内部 loopback 成功，时钟恢复。
- stage 3 注册 raw/control/standby 字符设备；PMIC GPIO16/19、SPI 初始化及 16 字节 ACK 实机通过。早期无 RX，lhd 提前退出。
- gps7 因 FIFO 系统调用 ENOTSUP 失败；tmpfs/HFS 尝试未通过，改用可写 APFS 后 FIFO 往返成功；gps11 select EFAULT，gps12 pselect mask 修正，之后 FIONREAD 轮询使 gps14 向 lhd 递交超过 7459 RX 字节。ESW:READY 之后 glgps 仍可能退出，经历 RTKLib 分配及 retention patch 警告。预建 gpspipe 与延迟 Location Services 启动曾未得到有效定位。
- 2026-12-21：联合 RAM 版服务启用（services=1），冷启动 Privacy 定位入口经两次机主确认出现；glgps 有界重试恢复实时 NMEA，至 390 epoch 仍 quality=0。历史 locationd 拒绝及冷启动行缺失的现象已部分解决。

剩余：定位来源（卫星/网络）与精度数据的日志归档、基于 BSSID 的 beaconDB 高精度定位、GPS 户外锁定与有效 GGA/RMC 坐标、GPS 优先及丢失回退的完整实机测试；关闭 App 精确位置后的降低精度回调，以及 glgps 退出原因、原厂服务兼容性与正式镜像集成。

源码：[GNSS README](../../source/fixes/gnss/README.md)、[集成](../MI8-INTEGRATION.md)。报告：`20261220-gnss-stage2`、`20261220-gnss-spi3`、`20261220-gnss-bridge1`、`20261221-integrated-cold`、`20261221-integrated-tkip`。
