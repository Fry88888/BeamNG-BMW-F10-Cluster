# BeamNG-BMW-F10-Cluster

简体中文 · [English](README.en.md) · [开发指南](docs/DEVELOPMENT.md) · [CCE 协议](docs/CCE-protocol.md)

让桌上的 BMW F10 仪表跟随 BeamNG.drive 的车速、转速、挡位和灯光。用浏览器打开控制台就能单独测试指针、切换显示模式，或检查游戏有没有发来数据。

**适配范围**　Johnson Controls 9291408-01 独立台架，ESP32 4 MB 和 MCP2515 8 MHz。其他仪表版本的灯位、显示和按键可能不同。请勿接入实车。

## 下载 BeamNG 模组

[下载 CCE4（默认）](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip) · [下载 CCE3](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip) · [发行说明](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases)

已有兼容固件的玩家请退出游戏，把其中一个 ZIP 原样放进当前用户目录的 'mods' 文件夹，再按下文第 5 步配置。两个模组都不含固件。若没有玩家包，请先阅读[源码构建说明](docs/DEVELOPMENT.md)。

## 已有完整玩家包时的安装步骤 · Windows

1. 找到已有的 `BMW-F10-Daily-20261218.zip`，完整解压到可写目录。先读包内 `README.txt` 和[接线核验](hardware-wiring.md)。只想看界面可直接打开包内 `Panorama-preview.html`，数据为模拟值。
2. **刷写会改写分区表和固件。** 仅使用专用板，按包内说明断电并准备 USB 连接。关闭串口监视器，双击 `1-Flash.cmd`，确认端口和备份提示，再输入 `FLASH`。遇到未知分区或报错就停止，保留备份。按说明恢复接线。
3. 首次配网见包内说明。电脑或手机与仪表接入同一可信局域网后，打开 [控制台](http://carcluster.local/bench)，记下设备 IP。域名打不开时用设备 IP 加 `/bench`。先用「全部手动」试表，再切回「全部跟随游戏」。
4. 完全退出游戏。通过启动器打开当前用户目录，运行 `2-Install-Mod.cmd`，按提示指定其 `mods` 目录。也可把包内 `mods` 下的 ZIP 直接复制过去，保留内层 ZIP。
5. 在模组管理器启用模组。进入 **Options → Other → Protocols**，打开 OutGauge UDP 和其他协议。目标填仪表 IP，端口填 **1102**。载入车辆，轻踩油门观察转速。

## 模组只启用一个

| 版本 | 位置 | 使用场景 |
| --- | --- | --- |
| CCE4 | `mods/` | 玩家包默认，提供更详细的故障、红线转速及重载信息 |
| CCE3 | `optional/` | 基础扩展，切换前移出 CCE4 |

手动正常但游戏无响应时，先查跟随模式、IP、端口和网络隔离。只有个别灯光或车门不响应时，换一辆游戏车辆再试，参见[开闭状态诊断](docs/BeamNG-opening-diagnostics.md)。[演示指南](docs/9291408-show.md)介绍了无需启动游戏的玩法。

**网络与版本**　上游网页服务含共享示例密钥。请勿将设备暴露到公网，也不要依靠内置证书确认身份。此版沿用 2026-12-18 Daily 成品，整理发布时未重新编译或进行游戏、实物复测。

基于 [r00li/CarCluster](https://github.com/r00li/CarCluster)。详见[许可证](LICENSE)和[第三方说明](THIRD_PARTY_NOTICES.md)。
