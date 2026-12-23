# Wi-Fi

截至 2026-12-21。**部分可用，实机验证。**

- 2026-11：WPA2-Personal/AES-CCMP 关联及 Safari 新网页、刷新实测通过；早期仅能关联不能访问互联网。
- 2026-12-14：R4 扫描、认证应答、RSSI、自动加入及历史 R4-BT5 自动连接成功；2026-12-19 本机安装后机主综合确认。
- 2026-12-20：一版 DT2 使 Wi-Fi 开关灰色，后续 RAM 版恢复扫描及 en0/ath10k 流量。因果以独立测试为准。
- 2026-12-21：默认集成 TKIP 补丁，混合 WPA/WPA2 AP 协商 CCMP 单播、TKIP 组播，关联和 Safari 新网页实测成功。静态 WEP40/104 open-system 仅主机编译、输入及分派测试通过。
- 2026-12-21：Wi-Fi 定位复用扫描结果，AP 不足时仅在空闲 station 队列触发被动扫描；新内核构建及 RAM 启动通过，实机查询包含 12 个 AP、HTTP 200，服务此次返回 IP 粗略定位。实际 BSSID 定位与被动扫描压力仍待验。详见 [定位服务](gnss.md)。

剩余：纯 WPA1/TKIP 单播、WEP 实际 join、WPA3 SAE、PMF、企业认证、长期稳定/吞吐和不同 AP；P2P/AWDL 见 [CarPlay](carplay.md)。

源码：[radio](../../source/fixes/radio/)、[集成](../MI8-INTEGRATION.md)、[历史实验](../EXPERIMENTS.md)。报告：`20261220-gnss-bridge1`、`20261221-integrated-tkip`、`20261221-integrated-wep`。

### 2026-12-22 · dipper 扫描可用，加入失败

独立回退三缓冲 RAM 版中，机主报告可扫描但加入失败。wsl/build-mi8-integration.sh 默认启用 MI8_TKIP，wsl/build-existing-wsl.sh 应用 radio overlay 和三项 TKIP 补丁。实际内核包含 source/fixes/radio/tkip/pure-tkip.py 的 CCMP/TKIP 分支字符串，与 20261221-integrated-tkip 一致。启动时 en0 已注册，初始 link down 不能判定认证失败。随后 Windows USB 和 fastboot 均未枚举手机，无法取得加入过程，不能确定与显示改动相关。恢复连接后查认证、关联、密钥协商及 DHCP。报告见 local/runs/20261222-metal-zc-ring/report.json。

2026-12-22 重试：保留同一内核和 ramdisk，仅改为 wifi_quiet=0、wifi_loud=1 并刷新 epoch。各段校验通过。机主已返回 Fastboot，构建机暂未枚举设备。见 local/runs/20261222-ring-wifi-retry/report.json。

同轮 USB 恢复后重新核验 dipper，RAM 启动成功。joined.log 记录 CCMP 单播、TKIP 组播，四次握手完成，en0 在 16.4 秒取得 IPv4，mi8-net 返回 HTTP 200、error=0。未更换驱动或网络配置，前次失败未复现，不能归因于日志开关。后续检查普通日志级别的重复加入和长时间稳定性。
