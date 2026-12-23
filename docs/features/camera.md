# 摄像头、软件 ISP、对焦与保存

截至 2026-12-21。**部分可用，实机 RAM 验证。**

## 最新结果

- 2026-12-20：后摄原生 4032×3024 RAW10（15,240,960 字节），30 帧约 15 fps，三缓冲 guard 未被改写；真实镜头位置控制 ACK。早期取帧 EIO、成片模糊、HEVC 保存约 10.7 秒；JPEG 候选将编码降至 277–292 ms，机主确认更清晰、更快。单张自动曝光前 RAW 很暗，无法用于光学锐度判断。
- 多摄切换启用 mi8_camera_multicam=1，报告三个物理流，长焦 ID 0xb001 进入 sensor streaming（当次切换前 provider 帧为 0）；前摄 ID 0x3141、102 帧，180° 方向纠正获机主确认。火炬可用但快门 LED 未亮，FlashMode 修正为字符串并加入测光流程，尚无 On/Auto 请求实证。
- 快速 AF 由约 6.9 秒降到 1.21 秒；2026-12-21 联合版三次点击结果 699/731/663 ms，机主确认前后摄取景，4032×3024 still 交付。旧时间戳导致照片索引异常；刷新 epoch 后机主确认照片可见，DCIM 44→46、可见 26→28，回收站不变。
- 12 月 21 日综合主机回归包含摄像头 90 个资源失败场景、TPG 18 场景与 IMX363 模式 129 用例；联合 Native Metal 候选仅观察到节点及捕获会话，尚需可见预览与保存交互回归。

剩余：实际长焦预览/成片验收，闪光 On/Auto 请求及测光、快门时曝光/实焦、视频录制、全部镜头切换/方向、长期稳定；联合候选照片跨重启回归与持久 boot 整合。历史照片保存确认来自指定运行，不能泛化到所有镜头。

源码：[camera README](../../source/fixes/camera/README.md)、[Bergamota 移植](../../source/fixes/camera/BERGAMOTA-PORT.md)、[集成](../MI8-INTEGRATION.md)。报告：`20261220-camera-af-native-v4`、`20261220-camera-switch-ram`、`20261220-camera-front-af-ram`、`20261220-camera-flash-af2`、`20261221-integrated-01`、`20261221-integrated-index`。

## 2026-12-19 至 20 日逐阶段历史

摄像头 2026-12-19 在之前的识别里程碑上新增 `mi8_camera_stage=4` RAM 诊断：GPIO75=TLMM EAST 后主摄上电、EEPROM 指纹 `0x35da2790`、IMX363 ID `0x0363` 的既有结论保持不变；新阶段以当前 XNU 的 app-SMMU 私有 bank、6 条精确 IFE 流路由和逐页 32 位 IOVA 窗口启动 CSID0/IFE0 640x480 RAW8 TPG。v2 内核完成三次 RAM 取帧：同加载器热态（bank 40，`BUF_DONE` 43.9 ms）与两次冷启动（bank 42，45.8 ms、45.4 ms）；三次槽 0 都写入 307,200 字节（FNV-1a `0x2cc819c5`）、其余 3 槽未改，SMMU 仅 `FSR=0x400` 格式字段且无翻译故障。三次都确认 `clock restore=yes`、SMR 先失效且 `SCTLR.M=0`、`routes_inert=yes`；超管拒绝 CBAR 恢复和原 `0x200ff` FAULT S2CR 恢复，故 `exact_restore=no`，这些 bank/路由保持惰性直到重启。热态运行约 80 s 后有 `oem stop` 有序返回；首次冷启动在阶段后仅 5 s 过早停止被记为 `hung`，把等待延长到约 90 s 的再次冷启动返回 `returned 1386251 0`、无 panic。未写 boot，持久启动仍是指南针镜像；真实 sensor RAW/ISP、三摄、用户态 `/dev/redwood-camera` 取景与保存仍未实现，Camera.app 尚不可用。详见 [摄像头说明](../../source/fixes/camera/README.md) 与 `local/runs/20261219-camera-ife-tpg/report.json`。

随后加入的 `mi8_camera_stage=5` 已在冷启动 RAM 中成功取得**真实 IMX363 mode 2 1920×1080 RAW10 一帧**：PLL2/PLL3 锁定，CSIPHY0 0x10000000，ID 0x0363，100 条原厂 sequence 全 ACK，帧长 0x099c、曝光 0x04be；WM0 `BUF_DONE`，SMMU 仅 `FSR=0x400`，2,591,986/2,592,000 帧字节被写入（guard 0，FNV-1a `0xab456ea7`），`raw result=0 frame_done=1`、`stage=5 end result=0`。时钟恢复为静止态、SMR 失效且 `SCTLR.M=0`、CBAR 仍为粘性惰性；加载器返回 `returned 1391060 0`，无 panic。较早的同型冷启动运行也得到真实帧但像素统计不同，日志字段缺陷已修复。此阶段仍只是**单次取帧**：连续流、AE/AF、软件 ISP、provider、Camera.app 预览和保存均未实现；未写分区，手机退出 XNULOADER 后在普通 fastboot。详见 `local/runs/20261219-camera-raw/report.json`。

`mi8_camera_stage=6` 进一步完成**三缓冲连续 RAW10** RAM 诊断：60/60 帧，三槽都收到数据（改写字节 2,588,365 / 2,588,256 / 2,588,294，guard 全 0，不同 FNV-1a），59 个帧间隔 32,660–33,915 us，合计 1,963,358 us（约 30 fps），SMMU 仍只有 `FSR=0x400`，无 panic，加载器返回 `1219670 0`。它每个 done 后轮换 WM0 地址；但仍是固定长度的内核诊断循环，不是可读写摄像头设备。Root 中 `libredwood-media.dylib` 的 `isp_*`/`RedwoodCaptureDevice` 是 POCO X5 Pro provider，不能当作 Mi 8 已接入；AE/AWB/AF、Mi 8 provider、Camera.app 预览与保存仍未完成。

`mi8_camera_stage=7` RAM 实验新增最小 `/dev/redwood-camera` 字符设备：启动时创建节点，`open` 启动后台连续采集，`read` 返回 `RWFRAME1` 头和已完成的最新 RAW10 槽，`close` 停流并恢复。首次运行现有 root 的旧 `libredwood-media` provider 确实打开节点并读到 `1920x1080`、sensor 1 的头；第二次请求 front sensor 2 时驱动仅在帧头回显请求的 sensor（硬件仍为 IMX363 mode 2），provider 随后报告 **95 帧**经软件 ISP 处理（曝光/增益/白平衡/lux 日志可见）。这证明内核到软件 ISP/provider 的帧通路已实际运行；但日志仍是 `0 pictures given`，Camera.app 画面与快门保存未验收，控制 write 目前只记录 sensor 请求并忽略曝光/对焦，不是完整控制面。

随后生成独立 `root-mi8cam-v2.apfs`，把旧 provider 替换为已适配的 Mi 8 单后摄 `libredwood-media-mi8.dylib`（对外保留 iPhone X 兼容格式描述，实际内核帧仍是 1920x1080 mode 2，由软件 ISP 缩放）。RAM 运行中 provider/FigCapture 正常启动采集并 **9 次**向 `PrimaryScaler` 交付软件 ISP 生成的 `1504x1128 420f` NV12 预览缓冲（`hakios: camera: PrimaryScaler: the first picture given`），真实 RAW→软件 ISP→FigCapture handler 通路已打通。该运行未触发 StillImageCaptureNow，未确认屏幕可见预览或照片保存；session 因提前停流仍记录 result=5，控制写入仍未驱动真实曝光/对焦。

### 2026-12-20 摄像最终进展

`hakios-alioth` K40 overlay 的 provider + NEON 软件 ISP 已接入 Mi 8 单后摄；用 `cam_skip_thumbnail_prepare=1` 精确替换 iOS 16.5 的 `-[BWMultiFilterThumbnailNode prepareForCurrentConfigurationToBecomeLive]` 后，稳定预览通过实机确认：冷启动交互运行中 **0 SIGSEGV**，hook 命中，两个正常会话处理 97/33 帧，约 6.2–6.6 fps。随后按一次快门：日志出现 `a photograph asked for`、`StillImage: 4032x3024 made of every pixel in 352 ms`、`StillImage: the first picture given (4032x3024 420f)`、`the photograph is given (1 so far)`，且机主确认 Photos 中新增可打开的照片。此前 `oem stop`→完整 stock fastboot 的实验已回退清理，不在此成果内。所有相机结果仍为 RAM-only，未写持久镜像。

随后参考 `hackios-redmi-k90-annibale`（`hackios-xnu-userland` e01ea0a5）的较新 `camera_isp` 行复用/定点 NEON 渲染，建立独立 `local/camera-provider-perf`；保留 alioth provider、AE、thumbnail hook 与计时。性能归因显示旧 `make()` 为 126–163 ms/帧而 FigCapture `give()` 仅 0.08–0.14 ms；切换 annibale ISP 后 `make()` 降到约 21.0 ms，预览实测 **20.9 fps**（基线约 6.2–6.6 fps，约 3.2×），机主确认画面正常且明显更流畅、快门后 Photos 仍新增可用照片，两次运行 SIGSEGV 均为 0。快门回归后续窗口约 20.2→13.6 fps，原因未单独隔离；旧 `cam_tone/cam_sat` 旋钮在新 ISP 中为兼容 no-op。证据与哈希在 `local/runs/20261220-camera-perf/report.json`。

