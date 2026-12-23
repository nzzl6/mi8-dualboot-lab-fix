# 原生 Metal 与地图

截至 2026-12-22。**部分可用，实机 RAM 验证。**

- 初期 Metal 探针注册 device/queue/texture 后 SIGSEGV；实验 VectorKit 与地图尚不能通过。
- gps50：原生 AIR/Mesa→Adreno PM4 路径增加 4× Depth32Float_Stencil8 独立 S8 平面，否则 582 次绘制缺少深度附件；261 项主机测试通过，闪烁仍存在。gps53/gps54 关闭 tiled 策略只改善观感。
- gps61 关闭零拷贝直扫（fb_native=1）解决闪烁，但拖动画面黑；保留图层状态、透明层按预乘 alpha source-over 合成。gps66/gps67 修复地图拖动黑屏与闪烁，恢复默认 tiled 策略。
- gps69 退出 watchdog 见 [GPU](gpu.md)；加有界日志后单次和联合两次退出正常，但原问题尚未复现。
- 新联合载荷使用 metal_all=1、fb_native=1，两次到桌面、地图退出正常，具备盘上 APFS；旧 allowlist 之外的原生 Metal 初始化尚未实测，Safari.History 多次 SIGABRT。
- 2026-12-21 定位版遗漏 MI8_NATIVE_METAL 造成地图渲染回归，已将原生 Metal 设为联合构建默认，保留 MI8_NATIVE_METAL=0 实验选项。恢复后地图退出再次复现 GPU timeout，IB1 12728 / 1,112,631 words，核心完成 12727。针对 Maps 改用原生 Metal sysmem 绘制，保留已验证 framebuffer 图层修复；同时修正客户端退出等待及缓冲释放。v2 日志确认 Maps exit(0)、无 GPU no-answer，待多次退出及地图视觉回归。
- 2026-12-22 v3 仍发生同类退出故障，确认三个失败 IB 均超过 20 位 IB_SIZE 硬件上限。现在按完整 PM4 包与 GPU 空闲边界在同一次提交中拆分原生 Metal IB，恢复原先的 GMEM 策略。新候选通过安全切分主机测试，实机验收见 [GPU](gpu.md)。

2026-12-22 IB 拆分联合版（`20261222-location-ibsplit`）已通过 261 项 Native Metal 测试及单独的 IB 切分测试，RAM 启动到桌面成功。机主确认地图显示、拖动缩放及重复退出均正常；最终实机日志观察到 Maps 五次 foreground → inactive、一次 inactive → foreground，GPU 提交持续至 18240，抽取日志未见 no-answer 或超长 IB 拆分事件。进程强制终止、实际超长 IB 触发和长期稳定性仍待验。

剩余：未修改应用/系统 Metal discover、真实渲染像素与所有应用回归、退出稳定性、长期 GPU 压力及组合镜像容量。浏览器图形问题见 [WebGL](webgl.md)。

源码：[native-dipper.md](../../source/fixes/metal/native-dipper.md)、[集成](../MI8-INTEGRATION.md)、[构建](../../wsl/build-hakios-metal.sh)。报告：`hakios-metal-dipper`、`20261221-metal-exit-device`、`20261221-native-metal-joint`。

### 2026-12-22 · dipper 原生 Metal 直扫（partial，host-tested）

此前内核构建和打包都强制 fb_native=1，Metal 即使通过 Texture::wrapSurface 共享 IOSurface，显示端仍走 CPU 合成。现在 wsl/build-mi8-metal-kernel.sh 和 tools/package-mi8-integration.py 共用 tools/mi8_scanout.py，普通原生联合包默认 fb_native=2。该模式作用于整个显示管线。WebGL 探针默认保持 1。构建时 MI8_METAL_ZERO_COPY=0 恢复旧路径，=1 显式开启。

MiniIOMobileFramebuffer.cpp 仅对符合扫描池、物理地址、步幅和格式要求的全屏单层 BGRA 调用 flipPresentZeroCopy 直接提交表面。多层等不合格帧仍可 CPU 合成。保留 source/fixes/metal/keep-layers.py 的图层继承、预乘混合和触发回退后的 30 帧保护。没有证明所有 Metal drawable 均共享或直扫。

Mi8Build 中对 DT2 载荷运行 6 组命令行测试，在源码副本验证两种内核默认值和图层补丁。见 local/runs/20261222-metal-scanout/report.json。未完整编译或启动。后续构建并 RAM 验证，分别对照全屏单层和地图叠层，每 300 次翻转检查 zero-copy / fallback 计数增量，结合应用场景确认命中，复测拖动、缩放、退出、闪烁与黑屏。历史模式 1 结果不能证明模式 2 稳定。

### 2026-12-22 · dipper 联合包测试

`local/runs/20261222-metal-zc-test/report.json`：Mi8Build 执行 `bash wsl/build-mi8-integration.sh 20261222-metal-zc-test` 成功。原生 Metal 261 项零失败，IB 拆分、内核及联合构建通过，mi8-refresh-epoch.py 校验载荷各段，确认 metal_all=1、fb_native=2。已核验 dipper、解锁状态、GPT 备份 CRC 和 darwin 容量。第一次临时启动 gps27.img 返回 OKAY，随后 30 次轮询未发现 xnuloader，Windows 也未枚举手机。此时未发送新载荷，无法归因于 Metal。需恢复 USB 后采集直扫计数并验证地图。

同轮重启后再次 RAM 测试成功，首次异常见 [启动](boot.md)。4 个扫描缓冲，1125×2436，步幅 4608。Maps 原生 Metal 活动可见，机主报告闪烁。前 900 次翻转直扫 898 次；第 948 次提交出现三层（mask=7），随后统计区间 901–1200 中 252 次回退。第 2264 次提交再次进入多层回退。累计 2400 次翻转，1883 直扫、517 回退、35 驱逐、38 替换。计数覆盖系统，不能作为 Maps 专属比例。30 帧保护已触发，仍有闪烁。MiniIOMobileFramebuffer.cpp 的回退使用同一个 fFlipPhys[0]，需验证 DPU 读取期间 CPU 是否覆盖同一缓冲，以及驱逐时序。

tools/mi8_scanout.py 已恢复默认模式 1，模式 2 需 MI8_METAL_ZERO_COPY=1。恢复后 6 组打包参数、2 组内核默认值测试通过。control/integrated.bin 只改变 fb_native 一个字节，未启动。后续对照同场景并验证独立回退缓冲及显示完成同步。未修改盘上启动镜像。

机主补充：打开地图、拖拽、缩放均闪，退出后约 1 秒仍闪。日志记录 swap 1298 起阻止直扫至 1327，和退出后短时持续现象相符，缺少逐帧时间对齐，不能据此确认因果。对照测试须覆盖以上四个场景。

### 2026-12-22 · dipper 独立回退三缓冲

wsl/build-mi8-metal-kernel.sh 在图层修复后应用 source/fixes/metal/scanout-ring.py。原模式 2 连续合成写同一显示缓冲。现将三块原生显示内存专供回退，直扫池单独申请 RAM。合成时排除已锁存和待锁存位置，两个锁存入口同步索引。等待回退提交超时则跳过本次提交。模式 1 仍为默认。

source/fixes/metal/test-scanout-ring.py 提取实际选择逻辑，48 组状态通过。MI8_METAL_ZERO_COPY=1 联合构建、RAM 启动及 APFS 挂载通过，驱动确认 2 个直扫表面和 3 个回退缓冲。机主复测地图无闪烁。USB 后续断开，无法确认新直扫比例。待联网地图加载、长期切换及内存压力回归。报告见 local/runs/20261222-metal-zc-ring/report.json。

同日 Wi-Fi 复测沿用相同内核。前 300 次翻转中 297 次直扫、3 次回退，确认三缓冲改动保留直扫能力。此为全系统计数。见 local/runs/20261222-ring-wifi-retry/report.json。

### 2026-12-22 · dipper 减少 CPU 合成（host-tested）

此前三缓冲解决读写冲突，多层仍经 drawLayer 在 CPU 混合，旧保护还会将合格的单层帧强制回退 30 帧。source/fixes/metal/keep-layers.py 已移除此延迟，保留图层继承和混合。tools/mi8_scanout.py 与 tools/package-mi8-integration.py 增加 MI8_CA_COMPOSE=1 试验，配合 MI8_METAL_ZERO_COPY=1 请求窗口服务器禁用 detached 表面并使用双缓冲，以匹配上轮两个直扫槽。开关存在不证明实际合成行为。未删除多层及非池表面的 CPU 保底路径。

5 组参数、48 组缓冲测试、完整联合构建和载荷校验通过。初次仅调整 CA 的实验在临时启动加载器后 USB 未枚举，未 stage。新版需核验 caenv 生效、地图前后图层数、直扫及回退增量、闪烁和黑屏。见 local/runs/20261222-metal-ca-compose/report.json 和 local/runs/20261222-metal-direct-resume/report.json。

同日 USB 恢复，确认 xnuloader idle，校验并刷新载荷后 stage、oem run。实机窗口服务器收到两个 caenv 参数，驱动注册 2 个直扫槽和 3 个独立回退缓冲，Maps 原生 Metal 活动可见，机主确认画面正常。第 300 次翻转为 299 直扫、1 回退，第 2100 次为 2099 直扫、1 回退、75 驱逐、59 替换。覆盖地图前后台切换的 1800 次翻转未新增 CPU 合成回退。Wi-Fi 加入成功，HTTP 200。统计为全系统显示提交，不能推断 GPU 内部无拷贝或无丢帧。首段 1 次回退来源、其他应用和长期稳定性待查。保留安全回退和显式构建开关。报告见 local/runs/20261222-metal-direct-resume/report.json。
