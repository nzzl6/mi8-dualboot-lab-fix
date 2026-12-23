# 双启动、UEFI 与 RAM 加载

截至 2026-12-21，小米 8 dipper，iOS 16.5。**部分可用，实机验证。**

- 2026-11-12：Android/iOS 原菜单两入口均进入过系统，正式 boot 回读一致。临时菜单 10 秒自动 Android；首次输入取消计时。
- 2026-11-14：FASTBOOT、TWRP 入口实测通过。充电整合遗漏 XNUP 复制造成 no payload，恢复复制及长度边界后 ARM64/QEMU 检查通过，临时启动进入 iOS；当时正式与临时版本尚有内核跳转停住的回归。
- 2026-12-19：重建固定 iOS 16.5/20F66；去掉 XNUP USB 等待入口，修正菜单硬编码 10 秒/Android，改为机主要求的 iOS 默认 3 秒。候选写 boot 并回读一致，机主确认进入桌面及自动选择。随后指南针候选再次 RAM 启动、仅写 boot、回读及重启成功，GPT 不变。
- 2026-12-21：联合 Native Metal RAM 载荷两次进入 SpringBoard；独立 boot 镜像打包受实测 64 MiB boot 容量限制失败，未刷入该联合版本。

剩余：解决新版组合镜像容量，重新验证正式双启动、Android 交接、冷启动和恢复入口；通用 profile、其他机型、公开外部字库组件的实机回归仍待完成。原菜单的默认选项与本机安装版存在版本差异。

源码/依据：[11 月修复](../UPDATES-2026-11-14.md)、[构建](../BUILD.md)、[验证](../VALIDATION.md)、[跨机型](../PORTING.md)、[README-FIX](../../README-FIX.md)。本地报告：`20261219-project-final`、`20261219-compass-fix`、`20261221-native-metal-joint`。

### 2026-12-22 · dipper RAM 加载器

见 local/runs/20261222-metal-zc-test/report.json。首次 fastboot boot gps27.img 成功返回后 USB 消失。机主照片显示 ArmCpuDxe / DxeCore 同步异常，转储 CPU 状态时递归异常，尚未 stage。完整重启后再次核验设备和相同镜像哈希，第二次 xnuloader 枚举、stage、oem run、APFS 挂载及 Maps 启动成功。未刷写。异常原因未确定，若重现需保留本次构建对应的 DXE 符号及异常寄存器。
