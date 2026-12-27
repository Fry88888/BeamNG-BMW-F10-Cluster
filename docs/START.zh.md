# 把 F10 仪表接到 BeamNG.drive

[首页](../README.md) · [English](START.en.md) · [接线](../hardware-wiring.md) · [Daily 2026-12-18](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/tag/daily-2026-12-18)

本指南适用于 Windows 完整包。已经装好兼容固件、只想更新游戏模组？[从第 3 步开始](#mod)。手边没有仪表，先玩[在线控制台](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)。它用模拟数据，不会连接你的设备。

## 1. 下载完整包，刷写 ESP32

先读[硬件与接线](../hardware-wiring.md)。以下步骤针对独立台架上的 **4 MB ESP32、8 MHz MCP2515、9291408-01**。开发板要用专用空板或已知分区兼容的同款板。无需安装 Git、Arduino IDE 或 Python。

下载 [BMW-F10-Daily-20261218.zip](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip)。完整解压到可写目录，找到 `1-Flash.cmd`、`2-Install-Mod.cmd` 和 `README.txt`。GitHub 自动提供的 Source code 压缩包用于开发，不含这些安装入口。

<details>
<summary>核对完整包是否下载完整</summary>

打开[校验清单](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/SHA256SUMS.txt)，在下载目录打开 PowerShell，运行：

~~~powershell
Get-FileHash .\BMW-F10-Daily-20261218.zip -Algorithm SHA256
~~~

用结果对照清单中同名文件那一行，忽略字母大小写。若不一致，停止安装，重新下载。

</details>

> **刷写会重写分区表和固件。** 不确定端口或遇到未知分区时停止，不要强制擦除。保留 `backup` 中的整板备份和同名校验文件，只用于原来那块开发板。不要分享备份、个人配置或 OTA 密码。

1. 断开仪表 12 V 和开发板 USB。暂时断开 ESP32 **D2 与 MCP2515 INT** 的连线。只接开发板 USB，关闭串口监视器。
2. 在设备管理器的「端口」里找新出现的串口。双击 `1-Flash.cmd`，输入实际的 COM 端口，核对后输入大写 `FLASH`。工具会检查文件和板子、备份再写入。中途不要拔线。
3. 等到「刷写完成」，拔掉 USB，在断电状态下恢复 D2 与 INT。复查接线和极性后再接回 USB、给仪表上电。遇到错误时保留错误信息和备份。

## 2. 配网，先试两根针

首次配网时，连接 `CarCluster` 热点，默认密码见包内 `README.txt` 第三节。浏览器打开 `http://192.168.4.1/`，选 **2.4 GHz** Wi-Fi。已有配置的板子若已连上路由器，可直接找设备地址。

电脑或手机切回同一个可信局域网，打开 [ESP32 控制台](http://carcluster.local/bench)。打不开时，到路由器找 ESP32 的地址，在浏览器里输入 `http://<设备IP>/bench`，把尖括号和文字一起替换掉。固件带共享示例密钥，不要把设备端口映射到公网。

记下网页顶部的**仪表 IP**。点「全部手动」，分别设成 **60 km/h** 和 **2000 rpm**。两根实体指针都跟上后，点「全部跟随游戏」。这一步可以在不开游戏的情况下做。

<a id="mod"></a>

## 3. 安装一个模组

完全退出 BeamNG.drive。通过游戏启动器找到**当前用户目录**，打开里面的 `mods`，把旧版 CarCluster 模组移到这个目录之外备份。

**第一次用完整包**，双击 `2-Install-Mod.cmd`，粘贴上述 `mods` 文件夹的完整路径。脚本会装入 CCE4。若提示同名文件已存在，先确认旧版位置。

**手动安装或换版本**，下表每行的两个来源任选其一。把选中的 ZIP 直接放进游戏的 `mods`，不要解压，也不要把整个刷机包放进去。

| 需要的版本 | 完整包内的位置 | 单独下载的文件 |
| --- | --- | --- |
| CCE4，含红线、故障详情和逐项信号状态 | `mods/carcluster_9291408.zip` | [carcluster_9291408-cce4.zip](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip) |
| CCE3，供只支持旧扩展的固件使用 | `optional/carcluster_9291408.zip` | [carcluster_9291408.zip](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip) |

## 4. 设置游戏

1. 启动游戏，在模组管理器里确认只启用了所选版本。
2. 打开 **Options → Other → Protocols**，启用 **OutGauge UDP** 和 **其他协议**。目标填第 2 步记下的仪表 IP，端口填 **1102**。这里只填 IP，别加 `http://` 或 `/bench`，也别填配网地址。
3. 载入车辆，原地踩油门看转速，再低速起步看车速。打开一扇车门，在「诊断与测试 → 车辆信号」里观察状态。不同车型提供的信号有差异。正常驾驶时可以关掉网页。

## 卡在哪一步？

- **没有 COM 口**。确认 USB 线能传数据，在设备管理器检查开发板的串口驱动。本项目使用的板子是 CH340。
- **手动时网页动，实表不动**。查看「仪表通信」的 CAN 错误计数。断电后按[接线表](../hardware-wiring.md)检查供电、唤醒、共地、H/L、晶振和终端。
- **手动有效，游戏无反应**。点顶部「全部跟随游戏」，确认 UDP 目标地址、端口和局域网隔离设置。
- **车速正常，车门或驾驶模式不动**。检查其他协议与模组是否启用，再换车对比。[车门信号排查](BeamNG-opening-diagnostics.md)说明如何判断车型有没有上报。

下一步可以[校表或设置换挡灯](WORKSHOP.zh.md)，也可以[用一首歌带动两根指针](9291408-show.md)。换板迁移设置时，先导出目标板的原配置，再按包内 `README.txt` 第五节操作。
