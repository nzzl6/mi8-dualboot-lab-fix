# CPU、DDR 与温控

截至 2026-12-21。**部分可用，固定上游历史实机证据。**

2026-11-19 的 dipper-xnu 记录确认动态 CPU/DDR governor（空闲约 825 MHz、DDR 2/16）、RedwoodGPU flush 合并与 300 秒性能实验；thermgov 默认 66 °C。上游减小渲染比例仅为可选实验，部分 Settings/Messages 运行崩溃。12 月本项目联合 RAM 已进入桌面，未重新量测 CPU、DDR 和温度。

剩余：大核渲染线程亲和性、长时负载/待机、温度与频率联动、电量消耗、热降频及新版联合配置性能回归。

依据：[固定上游功能记录](../../source/dipper-xnu/docs/STATUS.md)、[GPU](gpu.md)、[电源](power.md)。
