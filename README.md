# BMW F10 × BeamNG.drive

![Panorama · Comfort](docs/assets/comfort.png)

<p align="center"><sub>Panorama · 舒适模式｜项目控制台原始截图，仪表读数和连接状态来自浏览器测试。</sub></p>

<div align="center">

**在 BeamNG.drive 里踩下油门，看桌上的宝马 F10 实体仪表跟着升转速。**

简体中文 · [English](README.en.md) · [安装手册](docs/START.zh.md) · [历史实测](docs/FEATURES.md) · [开发指南](docs/DEVELOPMENT.md)

<a href="https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip"><img width="288" src="docs/assets/zh.svg" alt="下载完整刷机包"></a>

**[完整包](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip)**　·　[CCE4](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip)　·　[CCE3](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip)　·　[SHA-256](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/SHA256SUMS.txt)　·　[所有版本](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases)

</div>

> [!IMPORTANT]
> **仅用于独立台架，请勿接入实车。** 本项目主要适配 Johnson Controls **9291408-01** 标准仪表、4 MB ESP32 和 8 MHz MCP2515。其他仪表的灯位和液晶提示可能不同。

## 🏁 从这里开始

| 你想做什么 | 下载哪一个 | 接下来做什么 |
| --- | --- | --- |
| 没有硬件，先看界面 | 完整包 | 解压后双击 `Panorama-preview.html`，查看模拟数据 |
| 第一次装 Windows 台架 | **完整包** | 已含固件、工具和两版模组。先看[安装手册](docs/START.zh.md)，无需再下载模组 |
| 已有固件，只更新游戏端 | CCE4 或 CCE3 | 退出游戏，移走旧版，**只放一个 ZIP，不解压** |
| 想改代码或自己编译 | [维护源码](firmware-extension) | 按[开发指南](docs/DEVELOPMENT.md)获取固定版本的上游工程 |

## Panorama · 控制台截图

| Sport+ · 运动增强 | Eco Pro · 节能 |
| :---: | :---: |
| [![运动增强](docs/assets/sport-plus.png)](docs/assets/sport-plus.png) | [![节能](docs/assets/eco-pro.png)](docs/assets/eco-pro.png) |
| 全部跟随游戏。测试切入 Sport+ 后，刻度和背光变为红色。 | 混合联动。离线预览中只手动接管驾驶模式，其余五项仍跟随模拟输入。 |

点击图片查看原图。两张截图均使用测试数据。

## 🎛 一块仪表，能玩什么？

| 上车试一试 | 实体仪表上的变化 | 可以怎么调 |
| --- | --- | --- |
| 原地轰油门，再松开 | 转速针随发动机转速上升、回落 | 车速和转速可独立设置比例与平滑 |
| 换车、加油、热车 | 双路油位、机油温度和液晶水温分别变化 | 左右油位可分开校准空、半、满三个点 |
| 切换手动挡和运动模式 | 挡位与驾驶模式变化，Panorama 主题也能跟随换色 | 支持 P、R、N、D、S、M，部分高挡位在实表上显示为 8 |
| 开远光、打转向、拉手刹 | 观察灯光、箭头与提示音 | 实体转向静音会连同箭头一起关闭 |
| 打开车门或模拟爆胎 | 查看开门或胎压提示 | 取决于游戏车型和仪表。胎压提示不提供实时压力值 |

[查看完整功能与灯光记录 →](docs/FEATURES.md)　·　[车门与盖板诊断 →](docs/BeamNG-opening-diagnostics.md)

## 🎵 不开游戏也能玩

在已配网的台架上打开[演示页](http://carcluster.local/bench#demo)，先结束游戏输入和单灯测试。

- **14 秒模拟驾驶**　从点火、加速、换挡到停车熄火，看指针和背光一起收尾。
- **扫表与回放**　经典、同步、交错三种曲线可选，也能回看最近 10 秒的仪表读数。
- **音乐跳针**　选择电脑上的歌曲，让左右声道分别带动车速和转速。音频留在浏览器里。
- **灯光秀**　先试无需音乐的经典圣诞树，再玩随歌模式。结束后点「恢复游戏联动」。

[演示参数与停止方式 →](docs/9291408-show.md)

## 📡 游戏怎么带动指针？

```text
BeamNG.drive  →  UDP 1102  →  ESP32  →  MCP2515  →  CAN  →  F10
                              ↑
                       Browser /bench
```

OutGauge 提供基础读数，CCE 在同一地址和端口补充车型信号。网页也能单独控制 ESP32，所以可以先试指针，再接入游戏。手动正常而游戏不动时，优先检查跟随模式、目标 IP 和端口。

## 🔬 这块实表上，哪些灯真的亮过？

2026 年 12 月 7 日，项目记录了同一块 9291408-01 仪表的 **42 项检查，其中 34 项有可见响应**。

| 仅指示灯 | 灯和液晶 | 仅液晶 | 未响应 | 未记录 |
| :---: | :---: | :---: | :---: | :---: |
| **11** | **10** | **13** | 6 | 2 |

例如安全带独立灯未响应，但液晶可以显示系安全带提示。手动点亮与游戏自动联动需要分开看。[逐项结果和功能限制](docs/FEATURES.md)

## 📚 文档导航

[硬件接线](hardware-wiring.md) · [安装与排障](docs/START.zh.md) · [演示玩法](docs/9291408-show.md) · [协议字段](docs/CCE-protocol.md) · [从源码构建](docs/DEVELOPMENT.md)

**网络与版本**　上游网页服务含共享示例密钥。请勿将设备暴露到公网，也不要依靠内置证书确认身份。此版沿用 2026-12-18 Daily 成品，整理发布时未重新编译或进行游戏、实物复测。

基于 [r00li/CarCluster](https://github.com/r00li/CarCluster)。详见[许可证](LICENSE)和[第三方说明](THIRD_PARTY_NOTICES.md)。
