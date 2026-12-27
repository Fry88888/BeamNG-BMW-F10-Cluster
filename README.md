# BMW F10 × BeamNG.drive

简体中文 · [English](README.en.md) · [Windows 安装](docs/START.zh.md) · [接线](hardware-wiring.md)

把宝马 F10 的实体仪表接到 BeamNG.drive 上。游戏通过 Wi-Fi 把数据发给 ESP32，再由它通过 CAN 驱动仪表。升挡那一刻，桌上的转速针往回落，车速针还在往上走。

<a href="https://fry88888.github.io/BeamNG-BMW-F10-Cluster/"><img src="docs/assets/demo-zh.svg" width="225" alt="在线体验控制台"></a> <a href="https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip"><img src="docs/assets/zh.svg" width="225" alt="下载 Windows 完整刷机包"></a>

[![Panorama 控制台，舒适模式](docs/assets/comfort.png)](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)

*图为控制台截图，读数和连接状态均为模拟。* [点图在线试试](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)，选「运动增强」，再拖动车速滑块。车速停在你选的刻度，转速仍在变化。点车速旁的「手动」就能放开这一项。在线版只模拟六项控制和主题，扫表、灯光秀和设置要到 ESP32 上操作。

## 我的仪表能用吗？

这套台架用的是 **Johnson Controls 9291408-01**（260 km/h、8000 rpm）、**4 MB ESP32** 和 **8 MHz MCP2515**。先看仪表背面的件号和 CAN 模块的晶振。其他 F10 仪表的针脚、灯位和液晶提示可能不同。[查看接线和供电要求](hardware-wiring.md)

> 仅用于独立台架，请勿接入实车。固件使用共享示例密钥，控制台只在可信局域网内使用。

<a id="下载-beamng-模组"></a>

## 第一次装，还是只换模组？

- **第一次装**，下载 [Windows 完整包](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip)，解压后按[安装手册](docs/START.zh.md)刷写、配网、试表。包里已含两版模组，安装脚本默认装 CCE4。刷写会改动分区表和固件。
- **已有兼容固件**，退出游戏，把 [CCE4](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip) 或 [CCE3](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip) 中的一个 ZIP 放到当前用户目录的 `mods` 文件夹。移出旧版，保留 ZIP 原样。需要红线转速和更详细的故障信号就选 CCE4。

[Daily 2026-12-18 发行说明与校验文件](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/tag/daily-2026-12-18) · [自己编译](docs/DEVELOPMENT.md)

## 开车时，哪些会跟着变？

以下是 Daily 固件能处理的信号。基础读数来自 OutGauge，扩展项需要模组和车型提供数据。

- **指针和小屏**　车速、转速、油量、机油温度，另有液晶水温。支持 P/R/N/D/S/M、挡号和隐藏挡位。驾驶模式有 Traction、Comfort、Sport、Sport+、DSC OFF、Eco Pro。
- **点火和灯光**　区分通电、启动、熄火滑行和断电，可选待机、唤醒自检和日夜渐变背光。小灯、近远光联动、前后雾灯、转向、双闪、手刹都能跟车。断流后车速和转速归零，背光渐暗。
- **驾驶辅助**　区分 ABS、ESC、TCS 介入和 DSC 关闭，查看巡航状态与目标速度。可设固定换挡转速，汽油车和柴油车也能按红线的 95% 提醒。实表提醒要先选灯。Auto Hold 可跟车，也能用停车踩刹车模拟。
- **车况与故障**　查看四门、引擎盖、后备箱和四轮爆胎状态。CCE4 还能识别动力、变速箱和红线，分项开关发动机、润滑／油温、充电、水温、制动／过热、转向、DSC 七类实验提示。没上报的故障标为未知。

## ESP32 控制台还能做什么？

打开设备上的 `/bench`，点「仪表演示 → 模拟驾驶」，不用进游戏就能看起步、升挡、停车和熄火。

- **[边开边调](docs/WORKSHOP.zh.md)**　车速、转速、油温、油量、挡位、模式可单独接管或全部手动，一键恢复跟车。Panorama 有四种配色、动效开关和可清零的车速、转速、油温峰值。
- **校表和配灯**　调量程、修正、平滑、刷新和转速编码，分左右标定空、半、满箱。17 种信号可重新分配灯位，另设最多 12 条车速或转速规则，让指定灯常亮或闪烁。
- **[扫表和演示](docs/9291408-show.md)**　点火灯检、经典／同步／交错扫表、三点校表、14 秒模拟驾驶、最近 10 秒回放。用本地音乐分声道或镜像带动双针，灯光秀可选经典圣诞树、随歌或内置编舞。
- **手动测试**　逐灯开关，记录和导入导出灯测结果。气囊、安全带、ACC 只供灯测。可试发 BC 按键、语言和单位，测试巡航灯、左转 A/B 和清除变速箱提示。转向静音会同时关掉箭头。另有 EfficientDynamics 滑行指示、启动静噪和六组网关保活实验。
- **诊断和维护**　对照游戏输入、手动值、输出目标、CAN 错误和油表回传。支持配网、保存和迁移设置、USB 备份恢复、Wi-Fi 更新及回退。

**[实表记录与限制](docs/FEATURES.md)**　这块 9291408-01 有游戏联动、液晶水温和油表静态标定记录。油量从满箱降到半箱时，曾出现油针停在满箱的情况。42 项历史灯测中，34 项有灯光或液晶响应，6 项无响应，2 项未记录。门和轮胎的具体位置、巡航灯、仪表中文和新故障映射仍需实表复核。没有逐轮胎压数值、游戏校时和车外温度同步。

基于 [r00li/CarCluster](https://github.com/r00li/CarCluster) 开发。感谢原作者提供仪表驱动。[GPLv3](LICENSE) · [第三方许可与署名](THIRD_PARTY_NOTICES.md)
