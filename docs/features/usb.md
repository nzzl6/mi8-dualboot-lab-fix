# USB 调试与主机管理

## 2026-12-22 小米 8（dipper），partial，RAM 实测

USB 0 保留 XNULOADER。USB 2 的串口试验未枚举，已撤销构建和交接入口，旧产物仅作失败记录。USB 3 需显式选择，尚未设为默认。未刷 boot、未改分区、尚未通过正式配对，未导入证书或密钥。以下证据均在 local/runs/，各目录内含 report.json、SHA256SUMS 和日志。

- 20261222-usb-clean 与 20261222-usb-reconnect 保留基线和旧 PD 归档。移除 PD 注入后，基线及最终内核未检出 mi8pd。下方 PD 记录仅作历史参考。
- 20261222-usb-port 与 20261222-usb-probe 验证 USB 0 可枚举、传输、启动和两次读日志。直接合包超过容量，改用既有 RAM wrapper + stage。第一次交接返回 ownership denied，精简可选相机参数后启动成功。详见[集成说明](../MI8-INTEGRATION.md)。
- SDM845 主控制器 0x0a600000，SPI 133，QUSB2 PHY 0x088e2000，GCC 0x00100000，复位索引 15。使用固件已有设备模式及 PHY，轮询事件。按 [Linux SDM845 GCC](https://github.com/torvalds/linux/blob/master/drivers/clk/qcom/gcc-sdm845.c) 核对时钟。USB 0 实测 GDSCR 0xf8222000、GSNPSID 0x5533300a、SMR6 0x80000740、S2CR 4。该证据只覆盖固件持有控制器期间。
- source/fixes/usb/handoff.py 在 EFI stop 成功后写入 usbfree，停止轮询。kernel.py 从本地 Alioth 引入 EP0、bulk、总线复位和 AppleUSBDeviceMux。dma.inc 仅在控制器停机且路由匹配时尝试使用空闲 CB41，为 32 KiB 缓冲区建表。模拟寄存器测试通过，实机映射仍需证据。
- 20261222-usb-apple 与 20261222-usb3-apple 为新 EFI 和 USB 3 载荷。设备进入 iOS，Windows 未见 Apple USB 接口，Apple Mobile Device Service 正在运行，tools/mi8_apple_check.py 多次查询为 0 台。手机无信任弹窗。USB 0 中观察到 lockdownd 启动；该轮 USB 3 的 62078、信任、读取信息和重连尚未验证。mux.py 只接受 MobileGestalt 提供的身份，移除了参考设备的固定回退值。未导入证书或密钥。
- 20261222-usb0-apple 实机回读 mi8usb-status，确认日志跨重启保留。前三轮依次为 4、-6、-6。USB 3 首轮进入 DMA 设置后失败，尚未到描述符阶段。USB 0 读到 CB41 空闲，不能据此断言 EFI stop 后的路由与时钟。后续版在交接时清除 RUN_STOP 并有界清理旧事件，拆分失败码。未完成十次拔插、正反插、充电器切换、三次冷启动和电池、充电、Wi-Fi、触控、GPU 回归。未定位历史错误 43。

- 20261222-usb3-halt 手机 Safari 状态页为 -81，回读确认。旧判断混合 TLB 同步和两种故障。改用相机驱动的同步顺序，参照相机和音频驱动把 0x400 单独视为空闲位，保留其他故障判断。两个变动共同验证，无法单独归因。

### 当前实测结果

- 20261222-usb3-fsr 的 integrated.bin 通过 stage 与 oem run，持久日志显示 6 → 102。Windows 枚举 05AC:12A8，复合设备和 MI_01 均正常，Apple 驱动 423.36.0.0。MI_00 占位接口报 CM_PROB_FAILED_INSTALL，本轮未观察到错误 43。主机 test-dma.c 覆盖停机、路由、回滚及故障分支，test-mux.c 覆盖 16 组速度和配置描述符。
- 首次 Apple 服务列表为空。一次拔插后阶段 101 → 102，ListDevices 出现一台 USB 设备，曾短暂为空。该轮使用参考用户态 usbmux，Connect 62078 返回 0，QueryType 随后 EOF，设备名称和版本未读到；没有信任弹窗。Apple 原生通知订阅返回 0，观察窗口内未匹配到设备，未完成配对。20261222-usb0-muxlog 回读 /var/tmp/usbmux.log 尾部：3 次版本握手、93 次端口打开、92 次服务关闭、0 次主机重置、0 次拒绝、1 次其他；范围最多 256 KiB，可能包含多个会话。
- 20261222-usb3-kmux 换用内核侧 usbmux 桥（lockdown.inc，仅该候选）对照：第一次 RAM 启动 Windows 报设备描述符失败；第二次启动枚举复合设备和 MI_01，MI_00 仍是占位接口 FAILED_INSTALL。Windows Apple 服务列出 1 台 USB 设备；tools/mi8_apple_check.py 的 Connect 62078 返回 0，收到 QueryType 的 com.apple.mobile.lockdown 响应，ProductVersion 与 DeviceName 均可读（只记布尔值）。仍无“信任此电脑”，爱思助手不能连接。主机探测只做了只读查询，未发起正式 Pair；随后设备已不在 PnP，原生 MobileDevice 通知探测未匹配到设备。此轮证明 62078 响应与设备信息读取已通，不证明配对或已配对会话。
- 对照解释（源码推断，下一候选据此修改）：Lockdown 只把对端为内核（TCP_PEER_PID 0）的 loopback 连接当作 USB 通道。参考用户态 usbmux 进程的连接此前被当作普通本机进程，因而 62078 被立即关闭；usb3-kmux 的内核 socket 天然是 PID 0，响应恢复。20261222-usb3-peer 因此恢复完整参考用户态 usbmux（含对 PasswordProtected 的 com.apple.mobile.lockdown.request_pair 通知、Pair 结果统计），并在 XNU bsd/netinet/tcp_usrreq.c 的 tcp_lookup_peer_pid_locked 中对仅 hakios_usb_mux_pid() 的进程报告 PID 0。候选已主机编译成功，尚未实机启动；正式 Pair、用户手动信任和已配对会话仍未验证。
- 主机探测工具：tools/mi8_apple_check.py 仍只读、不配对；tools/mi8_apple_session.py 默认只读检查已配对会话，显式 --pair 才通过 Apple 已安装的 MobileDevice 服务发起正式 Pair，由手机系统弹出“信任此电脑”，需要用户在手机上点“信任”。工具不直接读写配对记录、密钥或设备值。下一步用 usb3-peer RAM 启动，先确认 62078 与设备信息，再发起 Pair 并验证 ValidatePairing/StartSession 与爱思助手连接。

## 2026-12-21 历史状态

Windows fastboot、TWRP/ADB 设备确认及备份有历史实证；XNULOADER USB staged RAM payload、日志获取、oem stop 有多轮实机结果，部分运行存在超时、USB 丢失或日志传输首次失败。2026-12-19 正常 iOS 关机可返回 XNULOADER，详见 [电源](power.md)。实验接口可调试但 Apple 标准 USB 管理通道仍未实现；恢复 lockdownd job 已有进程启动证据。

剩余：标准 Apple USB 设备管理协议、爱思/iTunes 识别及连接验证，USB 断连与多次冷启动稳定性。

依据：[历史实验](../EXPERIMENTS.md)、[安装](../INSTALL.md)、[集成](../MI8-INTEGRATION.md)。报告：`20261219-shutdown-fastboot`、`20261220-camera-flash-af2`。

## 2026-12-22 · dipper USB PD 受电端（partial，host-tested）

历史插线状态不能证明有 PD 合约。source/dipper-xnu/patches/xnu-mi8.patch 中 EXP-0135 记录了 PMI8998 电量计及 SMB2 USB 输入状态读取，未在该补丁定位到 PD PHY 收发或受电协议栈。

新增 source/fixes/usb-pd/dipper_pd.h，独立 C 策略，尚未链接进 XNU。仅考虑固定 5 V、9 V，按电源声明、平台预算和 2 A 上限选择功率较高的档位。9 V 预算为零时禁用高压。Accept 后仍需 PS_RDY 和实测 VBUS 在目标 ±5% 内。返回值是输入电流上限，调用方必须执行限流和故障断开。

Mi8Build GCC 15.2 严格编译及同目录 test.c 断言通过，含 9 V/2 A、弱电源、5 V 回退、乱序、复位及实时降流。见 local/runs/20261222-dipper-pd/report.json。未刷写、未实测。

下一步从 dipper 原厂设备树及匹配内核确认 CC/PD PHY 归属和可写通道，接入收发、超时、拔线复位、过压保护、温控与 SMB2 限流。RAM 启动后用 PD 分析仪核对报文与 VBUS，分别验证普通 5 V、9 V/2 A 和热降流。18 W 指接口输入目标，需记录实际电压、电流、电量和温度。

### 2026-12-22 复测（目标 dipper，机型未确认）

Mi8Build GCC 15.2 分别以 -O2 和 -O0 加 UBSan 编译运行上述 test.c，均退出 0，无诊断。Windows fastboot 34.0.5 枚举到一个端点，getvar product 返回 xnuloader，只确认加载器。ADB 首次无法写临时日志，改用本次运行目录后枚举成功，列表为空。未启动内核或刷写。仍需接入驱动后按上述方案实测。报告 local/runs/20261222-dipper-pd-retest/report.json。

### 2026-12-22 dipper 离线日志模拟

local/runs/20261222-pd-offline/report.json 与 events.csv 记录主机合成输入，末两列为策略允许的 mA 和计算上限 mW。未与手机通信。9 V 合约模拟跌至 5 V 时返回 0，若调用方没有复位，回升后直接恢复 2 A。接入前需验证故障复位及重新协商，不能依靠瞬时电压检查。检查的 XNU bsd/dev/board 未检出策略或 PD PHY 接口，电池读数不能代替 VBUS。设备离线日志及实际功率仍待验证。

### 2026-12-22 dipper 掉压复位修复（partial，host-tested）

source/fixes/usb-pd/dipper_pd.h 原先只在越界采样时返回零，仍保留 READY_PD。现在就绪后 VBUS 超出目标 ±5% 即清空合约。调用方需传入可写状态并执行返回的限流值。等待 PS_RDY 期间允许电源切换。相同离线回放中，9 V → 5 V → 9 V 的回升许可从 2000 mA 改为 0，其余事件一致。同目录 test.c 新增迟到 PS_RDY、重新协商、边界与过压测试。O2 和 UBSan 通过，见 local/runs/20261222-pd-fault-reset/report.json。后续需接入 XNU，验证实机断流、重新协商、离线日志及输入功率。

### 2026-12-22 dipper 实测前检查（host-tested，实测未启动）

Windows PnP 显示 Android Bootloader Interface，未确认机型，未发现可识别的功率计端口。20261222-metal-direct-resume 的 stage-1797921714.bin 生成于 14:41，早于 15:17 的策略修复。板级源码和该镜像的关键字扫描未找到 PD 接入证据，旧 final.log 未检出合约及 VBUS/IBUS 记录。未下发镜像或向手机发调试命令。需先生成含修复、收发和离线采样的构建，再用独立仪表核验。见 local/runs/20261222-pd-device-preflight/report.json。

### 2026-12-22 dipper RAM 诊断内核（partial，device-tested 仅采集）

正确的 iOS 16.5 构建源为 dipper-xnu/work/hackios/xnu-src/xnu-8796.121.2/bsd/dev/redwood_buttons.c。wsl/build-kernel-fix.sh 的 MI8_PD_LOG=1 选项运行 source/fixes/usb-pd/overlay.py，嵌入 observer.inc 和 dipper_pd.h，构建结束恢复原文件。依据本机 dipper-mp.dtsi 的 9 V 上限、pmi8998.dtsi、qpnp-pdphy.c、smb-reg.h 与 qcom-rradc.c。读 SMB2、PHY 使能和待接收 SOP、RRADC 输入寄存器。只解析候选 RDO，不写 PHY、充电器或 ADC。5 秒轮询和插拔时记录到 loader 内存，不能覆盖所有报文，重启会丢失。10 位输入码按 20000 mV 和 4715 mA 满量程换算，缓存可能陈旧。

20261222-pd-smb2-log 和 20261222-pd-phy-log 为中间构建，未上机。最终 20261222-pd-rradc 通过编译和封装。首次 fastboot boot 后枚举异常，恢复 dipper Fastboot 后延长等待，第二次 RAM 启动读回 running 和四组 mi8pd 实机记录。电脑端基线为缓存 4804 mV、483 mA，PHY disabled。未刷写。详见各 local/runs/<id>/report.json。合成数据仅用于 test-observer.c 测试。
