# 关机、重启、充电与时钟

截至 2026-12-21。**部分可用，实机验证。**

- 2026-11-14：菜单 PS_HOLD 关机拔线后 30 秒未重启；关机插线转原 Android 充电画面。iOS 滑动关机卡圈是独立问题。
- 2026-12-14 R4-BT5：PSCI SYSTEM_OFF 与 /dev、只读根卷的卸载处理进入历史构建；2026-12-19 整合正式安装后机主综合确认正常。
- 2026-12-19：RAM 模式正常 iOS 关机经 loader_return 返回 XNULOADER fastboot，实测无需按键。mi8_shutdown_fastboot 默认随 mi8_psci_off 启用；关闭该参数可保留 PSCI 物理关机。XNULOADER 是内存加载器 own fastboot，命令能力有限；该次未写 boot。
- 2026-12-21：DT2 固定 epoch 导致时间陈旧和照片索引异常；构建与 tools/mi8-refresh-epoch.py 刷新启动时刻，照片可见性回归通过。

剩余：可靠断电 RTC、物理关机与充电长时验证、电量计、待机耗电、睡眠/唤醒及新组合冷启动回归。

源码：[shutdown.py](../../source/fixes/shutdown.py)、[11 月修复](../UPDATES-2026-11-14.md)、[集成说明](../MI8-INTEGRATION.md)。报告：`20261219-shutdown-fastboot`、`20261219-project-final`、`20261221-integrated-index`。

- 2026-12-22 dipper [USB PD 受电策略](usb.md)仅通过主机测试，SMB2 限流与温控尚未接入，18 W 未实测。报告 20261222-dipper-pd。

2026-12-22 dipper RAM 内核已读到 RRADC USB 输入缓存与独立电池计量，电脑供电时 PHY 未启用。主动协商与输入限流控制未接入。见 [USB](usb.md) 及 20261222-pd-rradc/report.json。
