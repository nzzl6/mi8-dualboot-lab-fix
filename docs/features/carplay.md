# CarPlay 与 Wi-Fi P2P

截至 2026-12-21。**故障待解决，实机 RAM 诊断。**

- inventory：原厂 accessoryd 拥有 carpd.xpc 与 iAP2 接口，基线遗漏该 job；候选恢复原厂 job，iap2d 维持原厂禁用状态。
- p2p：增加 wifip2pd job，在 Mach lookup 启动后反复 exit(1)；carkitd 收到 accessory、报告 CarPlay 可用，但机主点击提示没有可见响应。
- p2p-diag：实机看到 Infrastructure RedwoodWLAN，BSD lo0/en0，缺 IO80211Interface；wifip2pd Sandbox check failed ENOENT。兼容驱动的 P2P user client 与虚拟接口 create/delete ioctl 94/95 缺失，尚待确认因果。
- annibale 参考：K90 P26 使用普通 STA 关联接收端 AP，P17 AWDL 独立。iOS 16.5 原厂 carkitd 的 carplay-attached 通知在基线缺失，主机候选恢复已确认的通知。该候选未 RAM 运行，参考项目也无接收端实测验收。

剩余：辨明 ENOENT 资源、receiver iAP2/Wi-Fi handoff、P2P/AWDL 是否必需，实际有线/无线配对、投屏、声音与断线恢复。

报告：`20261221-carplay-inventory`、`20261221-carplay-p2p`、`20261221-carplay-p2p-diag`、`20261221-carplay-annibale`。
