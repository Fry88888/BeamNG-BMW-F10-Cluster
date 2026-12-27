# BMW F10 × BeamNG.drive

简体中文 · [English](README.en.md) · [Windows 安装](docs/START.zh.md) · [接线图表](hardware-wiring.md)

把宝马 F10 的实体仪表接到 BeamNG.drive 上。游戏通过 Wi-Fi 把数据发给 ESP32，再由它通过 CAN 驱动仪表。升挡那一刻，桌上的转速针往回落，车速针还在往上走。

<a href="https://fry88888.github.io/BeamNG-BMW-F10-Cluster/"><img src="docs/assets/demo-zh.svg" width="225" alt="在线体验控制台"></a> <a href="https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip"><img src="docs/assets/zh.svg" width="225" alt="下载 Windows 完整刷机包"></a>

[![Panorama 控制台，舒适模式](docs/assets/comfort.png)](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)

*图为控制台截图，读数和连接状态均为模拟。* [点图在线试试](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)，选「运动增强」，再拖动车速滑块。车速停在你选的刻度，转速仍在变化。点车速旁的「手动」就能放开这一项。

## 我的仪表能用吗？

这套台架用的是 **Johnson Controls 9291408-01**（260 km/h、8000 rpm）、**4 MB ESP32** 和 **8 MHz MCP2515**。先看仪表背面的件号和 CAN 模块的晶振。其他 F10 仪表的针脚、灯位和液晶提示可能不同。[查看接线和供电要求](hardware-wiring.md)

> 仅用于独立台架，请勿接入实车。固件使用共享示例密钥，控制台只在可信局域网内使用。

<a id="下载-beamng-模组"></a>

## 第一次装，还是只换模组？

- **第一次装**，下载 [Windows 完整包](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip)，解压后按[安装手册](docs/START.zh.md)刷写、配网、试表。包里已含两版模组，安装脚本默认装 CCE4。刷写会改动分区表和固件。
- **已有兼容固件**，退出游戏，把 [CCE4](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip) 或 [CCE3](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip) 中的一个 ZIP 放到当前用户目录的 `mods` 文件夹。移出旧版，保留 ZIP 原样。需要红线转速和更详细的故障信号就选 CCE4。

[Daily 2026-12-18 发行说明与校验文件](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/tag/daily-2026-12-18) · [自己编译](docs/DEVELOPMENT.md)

## 接好后，先让表自己跑一遍

用浏览器打开 ESP32 的 `/bench`，点「仪表演示 → 模拟驾驶」。14 秒里能看到起步、升挡、停车和熄火。等两根指针都动了，再进游戏配 OutGauge。开车时可以关掉网页。

- [用音乐带动两根指针，或回放刚才的换挡](docs/9291408-show.md)
- [校准油表，用指示灯做换挡提醒](docs/WORKSHOP.zh.md)
- [哪些灯亮过，哪些提示只出现在液晶上](docs/FEATURES.md)

基于 [r00li/CarCluster](https://github.com/r00li/CarCluster) 开发。感谢原作者提供仪表驱动。[GPLv3](LICENSE) · [第三方许可与署名](THIRD_PARTY_NOTICES.md)
