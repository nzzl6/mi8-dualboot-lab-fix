# 存储、APFS 与 UFS

截至 2026-12-21。**部分可用，实机验证。**

- 2026-11：/private/var 原为 1.5 GiB RAMFS，截图因空间不足失败；提高至 1920 MiB 后保存、重启恢复通过。1984 MiB 与双 2 GiB 归档槽为后续实验。旧归档须核对代数、头与内容 CRC。
- 2026-12-19：已授权的本机重建完成 GPT 分区及 Darwin 镜像、约 12 GiB 可写 APFS 切片、Android ext4 初始化与回读。该设备布局存在真实闪存后端，历史 RAMFS 限制已部分解决；未完成整块 128 GB 闪存平均迁移。
- 2026-12-20：ShengUfs completion guard 移植在门铃清零且 OCS 未变化时停用原生路径、返回 I/O 错误。主机 overlay 验证通过，集成 fixture 通过；缺少故障注入与真机错误恢复验证。
- 2026-12-21：联合 RAM 载荷在现有可写 APFS 上创建、同步、重新打开 4096 字节；第二次启动读回旧标记并清理，Native Metal 联合两次运行也通过。APFS FIFO 创建/读写/删除亦经 GNSS 验证。

剩余：大文件、并发、断电、UFS 故障恢复、长期数据完整性与分区迁移。不同 RAM 诊断会有意使用 RAMFS；应按每次挂载日志判定。禁止复用设备特定布局。

源码：[storage](../../source/fixes/storage/)、[apfs](../../source/fixes/apfs/)、[历史存储](../STORAGE.md)、[集成](../MI8-INTEGRATION.md)。报告：`20261219-project-final`、`20261220-sheng-ufs-802f5568`、`20261221-integrated-01`、`20261221-native-metal-joint`。
