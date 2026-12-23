# 运动传感器与指南针

截至 2026-12-22。**部分可用，实机验证。**

- 2026-12-15：SLPI/FastRPC/IOHID 桥为 CoreMotion 提供约 20 Hz 加速度及磁力计原始数据，系统 CLHeading 尚无回调。
- 2026-12-19：cal19 适配器以 arm64 ALL 私下加载进 Compass；RAM 启动及 boot 安装后相对转动读数实测通过。
- 2026-12-20：磁北、磁南附近跳动，定位到单位重复换算和 iOS 26 旧校准不匹配。重新拟合三轴硬铁偏差与姿态补偿，保留一阶低通、变化上限和死区；按机主反馈移除中值去尖峰。
- 2026-12-21：新一轮 47 个诊断样本被旧场强门限全部拒绝，指南针卡住；重新三轴旋转得到 617 稳定样本、605 个 4 uT 内点、拟合半径 67.90 uT。新容差、低置信度设置后机主确认随转动更新。
- 2026-12-21 联合定位版：机主确认获得位置后度数显示为 __°，转盘仍有指向。内核传感器转发继续增长，原适配器真北字段固定返回 -1。将定位观察器合入 Compass 适配器、增加原生进程初始化和样本拒绝日志；使用本机有效的原生授权位置和 NOAA WMM2025 计算磁偏角，转换真北航向。NOAA 官方四个基准值主机测试通过。v2 实机确认适配器加载、磁偏角约 -6°、航向连续输出，但度数标签仍为空。
- 原厂 iOS 16.5 Compass 可执行文件反汇编确认：`updateDisplay:` 比较 `magneticFieldCalibrationLevel` 是否为 0，写入 `_hasCalibration`；`_updateDegreesLabel:` 在此字段为 0 时走占位分支。公开 CoreMotion 的 Low 枚举数值恰为 0，不能直接作为该私有有效性状态。v3 将已通过样本检验的 M8Motion 私有状态改为非零 1，公开 `magneticField.accuracy` 仍为 Low；未改变原生标签渲染和传感器数据。2026-12-22 RAM 实测：位置回调与磁偏角 -6.01° 可用，多个航向样本持续更新，机主确认度数显示恢复正常。随后 IB 拆分联合版再次实机确认度数正常。

磁场系数来自 [NOAA WMM2025](https://www.ncei.noaa.gov/products/world-magnetic-model/wmm-coefficients)，基准验证依据 [官方测试值](https://www.ncei.noaa.gov/sites/default/files/2025-02/WMM2025_TEST_VALUES.txt)。原始系数为公共领域美国政府材料。

剩余：真北/磁北绝对误差、不同姿态/磁环境、跨设备独立校准、系统级 CoreLocation heading、其他传感器和耗电。最新校准为本机 RAM 候选，正式镜像尚未更新。

源码：[Compass](../../source/fixes/compass/README.md)、[运动桥](../../source/fixes/motion/README.md)。报告：`20261219-compass-fix`、`20261221-integrated-sensors`、`20261221-integrated-index`、`20261221-integrated-tkip`。
