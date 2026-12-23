# Adreno GPU、提交队列与稳定性

截至 2026-12-22。**部分可用，实机验证。**

A630 原生路径经 RedwoodGPU 提交 PM4，跟随 [Metal](metal.md) 实机地图绘制。gps69 退出地图触发 watchdog 0x8badf00d，提交 8283、完成 8257，阻塞 IB1 属于 8258（1,199,438 words），当时 mi8_gpu_recover() 返回 false。增加 bounded IB1 诊断窗口（48 words），主机 overlay 和远程真内核构建成功；使用 RAM 版本复测地图退出正常，联合版两次 Maps 正常退出且抽取日志无 timeout，原故障未复现，诊断未实际触发。

2026-12-21 新联合定位/地图 RAM 版再次复现：退出时最后已提交 12760、已完成 12727；IB1 12728 为 1,112,631 words，CP 在尾部，IB1/IB2 remaining=0，CB1 FSR 0x400（未见翻译故障）。原 clientClose 等待全局最后 fence 达 1 秒会触发全局超时标记；新候选仅短时等待本客户端最后 fence，尚在执行的 buffer 转入全局延迟回收链表，完成后再释放。Maps 单独使用 Native Metal sysmem 绘制，避免已观察到的巨型 tiled IB；其他进程保留原渲染策略。v2 实机日志确认 Maps exit(0)，之后 GPU 提交持续至 16896，抽取日志未见 no-answer；仍需多轮退出和长时稳定性验证。

2026-12-22 v3 又复现相同超时（IB1 6397，1,241,138 words），说明仅切换 sysmem 不足。对照 Mesa 的 CP_INDIRECT_BUFFER 定义，A5xx 及后续设备的 IB_SIZE 长度只有 20 位，最大 1,048,575 words；此前三个失败样本均超过该值。原生 Metal 提交层现在在完整 PM4 数据包与空闲等待边界拆分超长命令流，多个 IB 在同一 kernel submission 中共用一个完成 fence；内核拒绝超长 IB，保留退出缓冲延迟回收及原版分层显示修复。安全分段主机测试通过，恢复 Maps 原默认 GMEM 策略。

2026-12-22 IB 拆分联合版（`20261222-location-ibsplit`）已通过 261 项 Native Metal 测试及单独的 IB 切分测试，RAM 启动到桌面成功。机主确认地图显示、拖动缩放及重复退出均正常；最终实机日志观察到 Maps 五次 foreground → inactive、一次 inactive → foreground，GPU 提交持续至 18240，抽取日志未见 no-answer 或超长 IB 拆分事件。进程强制终止、实际超长 IB 触发和长期稳定性仍待验。

剩余：定位 fence stall 原因、安全 A630 恢复、压力/长时测试、内存泄漏和其他应用退出；尚未建立端到端稳定 GPU 结论。

源码：[bound-gpu-report.py](../../source/fixes/metal/bound-gpu-report.py)、[原生调试](../../source/fixes/metal/native-dipper.md)。报告：`20261221-metal-exit-host`、`20261221-metal-exit-build`、`20261221-metal-exit-device`、`20261221-native-metal-joint`。
