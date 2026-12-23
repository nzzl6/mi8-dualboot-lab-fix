# WebGL 与 Safari 渲染

截至 2026-12-21。**故障待解决，实机日志诊断。**

联合原生 Metal 版日志确认 WebKit.GPU 存在、redwood-gl 产生绘制，但抽取日志未见 WebKit HakiosMetal 或 GPU no-answer 标记；Safari.History 重复 SIGABRT。现有信息不能确定具体页面失败原因。Safari 普通网页曾经 Wi-Fi 验证成功，详见 [Wi-Fi](wifi.md)。

现有 Dipper OpenGL ES 路径已支持，处理目标为 WebKit 的 WebGL。2026-12-21 独立 GL-over-Metal 实验已从当前源码与构建入口移除；原始实验报告留在 local/runs。

剩余：复现具体页面错误，按最小 WebGL1/2 context、clear、draw、readback 分阶段验证，检查 WebKit GPU 进程、ANGLE/现有图形后端的选择与初始化，排查 Safari.History。

报告：`20261221-webgl-diagnosis`、`20261221-native-metal-joint`。

## 2026-12-22 · Dipper WebKit GPU 候选

[ios-sunfish](https://github.com/Yofuness/ios-sunfish) 在 Pixel 4a 上实现了 Safari WebGL 1/2，图形路径为 Metal → SweetMetal2 → Turnip。本次沿用 Dipper 原生 Metal → Adreno 630，先单独验证 WebKit GPU 进程是否请求并取得 Metal 设备。

- [插件生成器](../../source/fixes/metal/native-plugin.py) 在 com.apple.WebKit.GPU 请求设备时记录 Metal 开关，并允许用 metal_webgl=1 单独开放该进程。RAM 打包入口见[集成说明](../MI8-INTEGRATION.md)。
- [验证页](../../source/fixes/webgl/probe.html) 可通过局域网静态 HTTP 服务在 Safari 打开。用 ?api=webgl 或 ?api=webgl2 分开执行，便于关联进程日志。核对 context、clear readback、draw readback，及三角形内外实际颜色。采集 WebKit.GPU 请求 Metal、设备初始化、shader/pipeline、GPU fault 和 Safari.History 崩溃证据。
- 主机验证通过：插件源文件生成成功，打包开关四种组合通过，Edge/ANGLE SwiftShader 的两个 API 均通过清屏、三角形及像素读回。报告为 local/runs/20261222-webgl/report.json。
- 当前 Windows 会话为 Administrator，未找到授权的 Mi8Build 环境。插件链接、RAM 打包以及 Dipper Safari/Adreno 630 验证仍待完成。若 Safari 未出现 Metal 请求日志，先核实该版本 WebKit 的进程名和实际选用的 ANGLE 后端。

同日实机轮次：通过授权账户的 SSH 会话在 Mi8Build 成功编译并打包。Windows fastboot 确认 dipper 后，用已核对摘要的历史 loader 启动候选，设备日志确认 SpringBoard 与 WebKit.GPU 启动。Safari 探针像素结果及 WebKit Metal 后端仍待核验。报告为 local/runs/20261222-webgl-device/report.json。

同轮实机补记：用户报告 Safari 打开高德 WebGL 地图时地图不显示，手机与构建机分属不同网络，局域网探针无法访问。追加 USB 日志可见 redwood-gl 绘制帧，未见 WebKit.GPU 请求 Metal 或 GPU no-answer 标记。先用公网的 Khronos WebGL 1/2 旋转立方体分别验证基本渲染，再定位高德页面及网路资源加载。
同轮补记：用户报告 Khronos WebGL 1 页未显示旋转立方体。后续 USB 日志见 WebKit.GPU XPC 子进程 exit(1)，仍未见 Metal 请求标记。退出与页面失败的因果关系待核实，WebGL 2 尚无结果。

2026-12-22 进程识别修正：launchd 日志中 XPC 服务标识为 com.apple.WebKit.GPU，实际可执行文件名为 GPU。旧插件按 getprogname() 匹配服务标识，无法覆盖该进程。生成器改为核对主 bundle 标识，并支持 GPU.xpc 的 WebKit 框架路径。候选构建记录见 local/runs/20261222-webgl-gpu-id/report.json。该修正能否进入 Metal 初始化并恢复渲染仍需实机验收。
修正候选已完成 Mi8Build 编译、打包及 Dipper 实机 RAM 启动，设备日志确认 SpringBoard。Safari 旋转立方体结果与 Metal 请求标记仍待复测。
修正候选复测仍未显示旋转立方体。USB 日志确认 WebKit GPU 再次启动，未见 HakiosMetal 初始化入口，Safari.History SIGABRT 复现。下一阶段需分别核实 ANGLE 是否开始创建 context、WebKit GPU 是否发现 RedwoodMetal 插件。

## 2026-12-22 · res 本地参考对照

res/ios-sunfish/docs/features/webgl.md 和 phone/metal2/NativeBridgeMetalFrontend.mm 记录了实机可用路径：WebKit GPU → ANGLE → Metal → SweetMetal2 → Turnip。ANGLE 先询问 supportsFeatureSet:4（iOS GPU Family 3 v1），再用 newLibraryWithSource:options:error: 编译 MSL。后续适配覆盖纹理视图 swizzle、采样器 LOD 钳位和 MSAA resolve。Mi 8 生成的 MetalDipper.m 已有源码库编译入口，但未检出 supportsFeatureSet: 的自有实现，实际继承行为需测量。现有日志未见 GPU 进程进入 HakiosMetal 初始化，因此先验证设备发现，再记录 feature-set 返回值与运行时 shader 编译结果。K90 资料仅确认普通网页、视频和第三方 OpenGL ES；alioth 文档确认 ANGLE 依赖 Metal；NativeMetal 的 AIR/NIR 支持属于编译器层证据。此次仅检索和比对源码，未改动设备或重新构建。

## 2026-12-22 · WebKit FeatureSet 4 实验

上轮 Safari 未绘制立方体且未见 Metal 初始化。根据 sunfish 记录，source/fixes/metal/native-plugin.py 在 metal_webgl=1 且 WebKit GPU 身份匹配时，记录原有 iOS_GPUFamily3_v1 查询结果并对该查询实验性返回 YES。此开关用于定位 ANGLE 的上下文创建条件，完整 Apple3 能力未经验证。另记录 GPU 进程加载 bundle、首次 MSL 编译的结果。Mi8Build 联合编译和打包通过。详见 local/runs/20261222-webgl-fs4/report.json。
实机通过 RAM 启动，USB 日志确认 SpringBoard，尚待 Safari 页面提示、FeatureSet 4 查询及像素证据。
FeatureSet 4 版用户复测：Khronos 页面显示 Your browser supports WebGL，实际画布空白。USB 日志确认 WebKit GPU 启动，未捕获插件加载、FeatureSet 或 MSL 标记。为避免依赖局域网，增加 source/fixes/webgl/localhost.c 提供本机像素探针。报告 local/runs/20261222-webgl-loopback/report.json。
回环候选编译打包成功，实机 RAM 日志见 webgl-probe: loopback ready 与 SpringBoard。Safari 本机访问 http://127.0.0.1:8765/ 验证两种 API 及红底绿三角形。

10:31 实机回环探针：WebGL 1 和 2 均取得对象，但 VERSION 为 null，首次检查错误得到 0x9242（CONTEXT_LOST_WEBGL），随后两者触发 context lost。旧探针在 clear 之后才取错误，无法归因到 clear。日志见 GPU 启动，未见 WebKit Metal 加载、能力查询和编译标记。sunfish 11 月 3 日 06:25 有类似症状；本机尚未确认同一原因。Maps 使用单独的 mi8Device() 注册入口，需独立核实 WebKit 的设备发现。probe.html 加入初始错误、版本及上下文状态检查，Node 模拟两种失败均通过，尚未重新部署修订页。

## 2026-12-22 · WebKit GPU 默认设备注册

对照本机 Maps 适配器和 MiniIOMobileFramebuffer.cpp，Metal 默认发现依赖 IOAcceleratorES 的插件属性和系统扩展目录，候选插件位于 /redwood/lib/RedwoodMetal.bundle。此前仅修改插件内部的准入条件，实机两个 API 均报 0x9242。
本轮 source/fixes/webgl/device.m 在 WebKit GPU 内使用 source/fixes/metal/mi8-device.h 的 mi8Device()。先查询默认设备，空缺时按配套 iOS 16.5/20F66 路径注册，回读设备类并查询 FeatureSet 4。该查询使用实验性能力应答，需单独确认 ANGLE 实际绘制。主机编译通过，有两条旧版 Metal 能力查询弃用警告。RAM 启动日志见适配器配置和 loopback ready。证据 local/runs/20261222-webgl-register/report.json。
更正：第一轮使用 launchd 日志短名 GPU，未见适配器日志。核对配套 cryptex 确认可执行文件名为 com.apple.WebKit.GPU，目录为 com.apple.WebKit.GPU.xpc。第二轮按实际文件名匹配，报告 local/runs/20261222-webgl-register2/report.json。
10:45 第一轮用户截图确认两种 API 首次检查均报 context lost (0x9242)，尚未清屏。第二轮构建通过，实机启动日志确认完整文件名和 loopback ready。
第二轮实机确认注册成功：WebKit GPU 加载 RedwoodMetal.bundle，registered=1，默认设备回读 HakiosMetalDevice，FeatureSet 4 继承值 0、实验返回值 1。首批日志确认 CoreAnimation 管线链接；WebGL 绘制仍需独立读回。
用户第二轮复测仍报 0x9242。FeatureSet 4 日志可由适配器自检产生，尚不能证明 ANGLE 发起该查询。未见首次 MSL 编译标记，需核实 EGL 初始化与 ANGLE 实际设备请求。

## 2026-12-22 · ANGLE 能力查询对照

上轮 FeatureSet 4 可能仅来自注册自检。source/fixes/webgl/device.m 已移除该查询；source/fixes/metal/native-plugin.py 对 WebKit 实验设备限量记录 FeatureSet 调用来源、原值和结果。仅对直接来自 ANGLE 的调用试用 sunfish 的 0–10、12–14 能力范围和 Apple3 family 应答。该应答尚无完整硬件兼容性证据。Mi8Build 编译和打包通过。启动前 Windows fastboot 枚举中手机消失，实机待重新连接、核验并执行回环探针。报告 local/runs/20261222-webgl-angle/report.json。
USB 恢复后重新核验 dipper、解锁状态和 loader 摘要，RAM 启动成功。angle-boot.log 确认 SpringBoard 及本机探针就绪。
本轮第二次读取日志时 oem log 阻塞，fastboot 枚举显示问号，product 读取返回 Too many links，停止了挂起的主机读取。尚未取得本轮 ANGLE 调用记录，无法由此判断 GPU 是否故障。
用户确认 ANGLE 诊断版实机仍报 0x9242。Windows 的 Android Bootloader Interface 状态为 OK，但 fastboot 设备标识为问号，单设备 getvar result 仍返回 Too many links。无法确认 ANGLE 是否实际进入兼容分支。恢复 USB 后先提取当前日志，保留本次测试现场。

## 2026-12-22 · 手机端本地状态

USB 重连后无法识别，增加 source/fixes/webgl/events.h、device.m、localhost.c、probe.html 及 Metal 生成器中的本地事件。仅回环 UDP 传输有限事件编号，Safari 页面读取 /status，显示本轮服务启动以来的设备发现、ANGLE 能力查询与 MSL 编译事件。事件可能丢失，空结果无法证明某函数未被调用。Mi8Build 打包成功，主机验证页面响应、事件过滤和保留通过，手机尚未部署。报告 local/runs/20261222-webgl-local-status/report.json。
