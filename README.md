# BMW F10 × BeamNG.drive

<p align="center"><a href="https://fry88888.github.io/BeamNG-BMW-F10-Cluster/"><img src="docs/assets/demo-zh.svg" width="288" alt="在线体验控制台"></a></p>

**[点这里试试控制台 ↗](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)**　切到「运动增强」，再拖动车速滑块试试。无需下载，也不用接仪表。

[![Panorama · Comfort](docs/assets/comfort.png)](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)

<p align="center"><sub>Panorama · 舒适模式｜项目控制台原始截图，仪表读数和连接状态来自浏览器测试。</sub></p>

<div align="center">

**把一块拆车的宝马 F10 仪表，接到 BeamNG.drive 上。**

升挡时看转速针往回掉，模拟驾驶结束时看背光慢慢暗下去。刚才那脚油门，还能让实体表再跑一遍。

简体中文 · [English](README.en.md) · [安装手册](docs/START.zh.md) · [图解玩法](docs/WORKSHOP.zh.md) · [历史实测](docs/FEATURES.md) · [开发指南](docs/DEVELOPMENT.md)

<a href="https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip"><img width="288" src="docs/assets/zh.svg" alt="下载完整刷机包"></a>

**[完整包](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip)**　·　[CCE4](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip)　·　[CCE3](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip)　·　[SHA-256](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/SHA256SUMS.txt)　·　[所有版本](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases)

</div>

> [!IMPORTANT]
> **仅用于独立台架，请勿接入实车。** 本项目主要适配 Johnson Controls **9291408-01** 标准仪表、4 MB ESP32 和 8 MHz MCP2515。其他仪表的灯位和液晶提示可能不同。

<a id="下载-beamng-模组"></a>

## 第一次装，下载哪一个？

| 你想做什么 | 下载哪一个 | 接下来做什么 |
| --- | --- | --- |
| 没有硬件，先试控制台 | [直接在线体验](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/) | 模拟车速和转速，可切换模式、手动接管。灯测和校表需要实体台架 |
| 第一次装 Windows 台架 | **完整包** | 已含固件、工具和两版模组。先看[安装手册](docs/START.zh.md)，无需再下载模组 |
| 已有固件，只更新游戏端 | CCE4 或 CCE3 | 退出游戏，移走旧版，**只放一个 ZIP，不解压** |
| 想改代码或自己编译 | [维护源码](firmware-extension) | 按[开发指南](docs/DEVELOPMENT.md)获取固定版本的上游工程 |

## 先试一趟：不进游戏，让仪表自己跑 14 秒

第一次接好表，先别急着开 BeamNG。让电脑和 ESP32 连上同一个局域网，打开 [仪表控制台](http://carcluster.local/bench)，点左侧 **演示 → 模拟驾驶**。域名打不开，可以把地址里的 `carcluster.local` 换成板子的 IP。

![仪表演示、扫表预设和音乐跳针实际操作面板](docs/assets/demo-panel.png)

看一眼转速针。它先升到怠速，左转灯闪起来，车速一路升到 70 km/h。加速途中转速会掉下来两次，模拟升挡。第 8 秒开始减速，换右转灯，停稳后回 P 挡、拉手刹，最后熄火。整段由 ESP32 自己跑。

**这趟跑通了，再装游戏模组。** 如果网页读数在变，实体指针却没动，先看「诊断与测试 → 仪表通信」里的 CAN 错误计数。这个阶段还用不到游戏端，反复重装 Mod 也解决不了问题。

## 接上 BeamNG 后，试试只接管一根针

游戏里油箱还剩 62%，你想看看实体油表的半箱刻度准不准。不用把游戏里的油烧掉。可以边跑边试，车速、转速和挡位照常跟随。

1. 看首页第一张图右侧的 **联动控制**。只把「油量 %」改成 `50`，不要点「全部手动」。
2. 这时油量旁边会变成「手动」，右上角显示 **手动 1 / 6**。在游戏里加速、换挡，油针留在半箱，其他读数继续走。
3. 点油量旁的「手动」就把这一项还给游戏。想一次交还六项，点页面顶部「全部跟随游戏」。

| Sport+ · 游戏控制全部六项 | Eco Pro · 只接管驾驶模式 |
| :---: | :---: |
| [![Sport+ 全游戏联动](docs/assets/sport-plus.png)](docs/assets/sport-plus.png) | [![Eco Pro 混合联动](docs/assets/eco-pro.png)](docs/assets/eco-pro.png) |

右图用同样的方法只换了驾驶模式。点下方「节能」，整个 Panorama 面板变绿。再点「游戏联动」，只释放驾驶模式。刚才如果还锁着油量，油针依然会停在半箱。

## 想听歌，还是想看刚才那脚油门？

**回放刚才的加速。** 在游戏里跑一段二挡升三挡，停车后马上点「回放 10 秒」。板子每隔约 100 毫秒记一笔，最多保留 100 笔。看转速掉下去时车速还在不在涨。只记录了几秒就只放几秒，游戏本身不会倒带。

**用一首歌带动两根针。** 先退出驾驶，等游戏输入停止。展开「音乐跳针与圣诞树灯光秀」，选「音乐跳针 · 左右声道」，加载本地歌曲，灵敏度先用 3。左声道低频带动车速，右声道带动转速。想让两根针一起踩点就换「双针镜像」。歌曲留在电脑上。

**没准备音乐也可以试。** 点「经典圣诞树 · 14 s」看灯组轮换。选「圣诞树 · 专属编舞」可以听到浏览器现场合成的 36 秒钟琴版《铃儿响叮当》。[演出时序与停止方法](docs/9291408-show.md)

## 用原车指示灯做换挡提醒

![转速达到 6000 时让小灯按 800 毫秒周期闪烁的示例](docs/assets/rpm-rule.png)

打开 **规则 → 自动灯光与触发点 → 添加触发点**，照图选转速、6000、小灯、闪烁、800 毫秒，点「保存灯光设置」。退出演示和单灯测试，先让小灯的其他来源保持关闭。

试着把转速从 5900 调到 6100，再退到 5980。灯应该还在闪。降到 **5950 rpm** 才解除这条规则，避免转速卡在 6000 附近反复开关。最多能设 12 条，车速也可以用来触发。试完点「删除」，再保存一次。

经常换车的话，打开「仪表设置 → 驾驶联动 → 按红线提示换挡」。符合条件的车型会取游戏红线的 **95%**，比如 7000 转对应 6650 转。拿不到有效数据时用你填的固定值。[两种提醒怎么选](docs/WORKSHOP.zh.md)

## 这块 F10 实表，哪些地方容易看错？

2026 年 12 月 7 日，我们在一块 **9291408-01** 上记录了 42 项灯光测试。11 项只亮灯，10 项灯和液晶都有反应，13 项只在液晶出现提示。还有 6 项没有反应，2 项没有记录。

| 你可能看到的现象 | 这块表实际怎么显示 |
| --- | --- |
| 没找到独立的安全带灯 | 单灯测试没有响应，换成 CC 91 后液晶出现系安全带提示 |
| 转向灯声音没了，箭头也不亮 | 「实体转向静音」同时关掉了两者，在诊断里点「恢复实体转向」 |
| 换成九挡车，仪表最多显示八挡 | 当前 BMW 输出把 D/S 9 挡、M9 和 M10 显示为 8，游戏里的挡位不受影响 |
| 右边小表已经热了，液晶温度却不一样 | 小表显示机油温度，液晶可以单独显示冷却液温度 |
| 看得到爆胎提醒，却找不到每条轮胎的气压 | 扩展协议提供轮胎异常状态，无法给出四轮实时压力值 |

[逐项灯光记录](docs/FEATURES.md) · [校表、灯测和车辆信号图解](docs/WORKSHOP.zh.md) · [车门与盖板诊断](docs/BeamNG-opening-diagnostics.md)

## 从游戏到桌面，中间做了什么？

我们以 [r00li 的 CarCluster](https://github.com/r00li/CarCluster) 为基础，针对这块 F10 做了游戏端 Lua 模组、ESP32 扩展和浏览器控制台。日常驾驶时可以关掉网页，游戏直接把数据发给 ESP32。

| 想看哪一段 | 从这里读 |
| --- | --- |
| 游戏里换了车，点火、车门、红线等数据从哪来 | [Lua 发送端](beamng-mod/lua/vehicle/protocols/carcluster_9291408.lua) · [CCE 字段表](docs/CCE-protocol.md) |
| OutGauge 和 CCE 都发到 UDP 1102，板子如何分辨 | [协议解析](firmware-extension/BenchProtocol.h) · [联动与演示逻辑](firmware-extension/BenchFeatures.cpp) |
| 网页怎么切换手动控制、分析本地音乐 | [控制台源码](firmware-extension/web) · [构建指南](docs/DEVELOPMENT.md) |

**关于截图和版本**　本文使用项目控制台的实际页面，画面中的车辆信号和规则参数为演示数据。实表结果来自历史测试记录。发布时沿用 2026-12-18 Daily 成品，未重新编译或复测硬件。上游网页服务使用共享示例密钥，请仅在可信局域网内使用。

[硬件接线](hardware-wiring.md) · [安装与排障](docs/START.zh.md) · [许可证](LICENSE) · [第三方说明](THIRD_PARTY_NOTICES.md)
