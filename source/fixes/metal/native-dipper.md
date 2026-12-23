# Xiaomi 8 原生 Metal 调试记录

在 Mi8Build 中从项目根目录运行 `bash wsl/build-hakios-metal.sh`。依赖本机的 Theos、iOS 16.5 SDK、LLVM 21、Mesa 构建目录及脚本中固定版本的两个本地仓库。构建会重新导出上游代码到 `local/runs/hakios-metal-dipper`，修改应写在移植脚本中。生成的 `out/ios/HakiosMetal` 由测试镜像作为 RedwoodMetal.bundle 的可执行文件加载，主类为 HakiosMetalDevice。

插件使用 AIR 和 Mesa 编译器生成 Adreno 着色器，hakios-metal 生成 PM4，经 RedwoodGPU 提交给内核。该路径不使用 Vulkan。仅允许 backboardd、metal35、Maps 创建设备。测试包依赖本机提取的 VectorKit.metallib，不随源码分发。

## 2026-12-21：地图闪烁、黑屏与复现结论

- `gps50`：地图请求 4× `Depth32Float_Stencil8`。旧驱动拒绝，导致随后的 582 次绘制缺少深度附件。`source/fixes/metal/msaa-stencil.py` 增加独立的 4× S8 平面布局、清除和 4× 测试；261 项主机测试通过，但真机仍闪烁。
- `gps53` / `gps54`：关闭 Metal 的 `metal_gmem_draws` 仅在观感上有改善，不能修复。诊断显示主地图通道使用 4× BGRA8_sRGB 颜色加 4× D32S8，裁剪/深度状态正常，驱动无绘制拒绝；内核收到常规的单图层与缺省图层交换。
- 参考 `res/hakios-alioth` 的两个显示修复并移植进 `source/fixes/metal/keep-layers.py`：
  - `62c861f3`：swap 的 `SWAP_LAYERS_SET` 只更新指定位，`SWAP_LAYERS_CLEARED` 才清除；其余图层沿用上一 swap，并把补回的图层写回 SET 位。
  - `29fc2895`：应用的整屏图层在零拷贝直扫与 CPU 复制间切换时会出现两套缩放路径交替。补入单一路径窗口（本移植在 `fb_native=2` 下生效），回退后 30 帧内强制走复制。
  - 参考 Alioth 的 `pixel_over` 与 2026-12-19 `fb_layers_up` 的层叠结论：Mi8 的 CPU 路线按 layer 0→3 合成，上层对下层做预乘 alpha source-over，不再用透明帧覆盖整幅地图。此修复同时解决拖动后地图区域变黑而按钮正常的现象。
- `gps61`：仅用启动参数 `fb_native=1`（关闭零拷贝直扫，保留三块 flip 缓冲）时不再闪烁，但拖动后地图变黑（透明上层覆盖地图）；由此确认闪烁来自显示路径，黑屏来自层合成。
- `gps66` / `gps67`：应用层合成修复 + `fb_native=1`。`gps67` 同时移除 `metal_gmem_draws=0`，恢复 Metal 的默认 tiled 路径策略；打开并拖动地图持续可见、不闪烁、不变黑，按钮正常。`wsl/build-mi8-metal-kernel.sh` 将 `fb_native` 默认由 2 改为 1（三块 flip 缓冲，`fb_queue=2`、`fb_threads=3` 默认不变）。
- 退出回归仍未完成：`gps69` 在关闭地图触发 SpringBoard watchdog（`0x8badf00d: failed to terminate gracefully`）时，GPU 停在 submission 8283 / core 8257；日志显示卡住的 IB1 属于 submission 8258，长达 1,199,438 words，而 `mi8_gpu_recover()` 仍是返回 false 的桩。该问题位于 Metal/GPU 队列收尾，和已解决的显示闪烁是两件事，尚不能声称端到端通过。

主机 `make -j6 test` 为 261 tests / 0 failed checks。真机结果来自 RAM 启动；未写 boot。诊断日志、启动包和哈希在 `local/runs/20261220-gnss-spi3/`、`local/runs/hakios-metal-dipper/report.json`（均不随公开源码分发）。
