# 应用、照片、设置与系统服务

截至 2026-12-21。**部分可用，实机验证。**

- 2026-11 两个测试 IPA 经 Mach-O 执行位修正进入首页或登录，重启保留；设置、照片和截图曾验收。截图空间不足见 [存储](storage.md)。
- 2026-12-20 原 Camera/Settings 图标缺失，经 MobileGestalt cache 刷新，机主确认出现。恢复 stock lockdownd launch job，运行日志无退出；设备名称修改与跨 reboot 持久性待测。
- 2026-12-21 冷启动定位设置行、授权入口已在两轮测试确认；有效 GPS 见 [GNSS](gnss.md)。照片缩略/可见性经过 epoch 修正恢复，详见 [相机](camera.md)。地图、Safari 的 GPU 状态分别见 [Metal](metal.md)、[WebGL](webgl.md)。

剩余：名称保存、应用安装/启动/退出回归、登录/推送/音视频、完整照片库与应用数据库一致性；爱思/iTunes 所需 USB 管理协议见 [USB](usb.md)。

依据：[历史实验](../EXPERIMENTS.md)、[验证](../VALIDATION.md)。报告：`20261220-camera-flash-af2`、`20261220-gnss-spi3`、`20261221-integrated-cold`、`20261221-integrated-index`。
