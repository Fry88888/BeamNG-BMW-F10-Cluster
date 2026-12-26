# BMW F10 × BeamNG.drive

<p align="center"><a href="https://fry88888.github.io/BeamNG-BMW-F10-Cluster/"><img src="docs/assets/demo-en.svg" width="288" alt="Open live demo"></a></p>

**[Try the dashboard in your browser ↗](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)**　Switch to Sport+, then drag the speed slider. No installation or hardware required.

[![Panorama · Comfort](docs/assets/comfort.png)](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)

<p align="center"><sub>Panorama · Comfort | Control panel screenshot from a browser test. Readings and connection status are simulated.</sub></p>

<div align="center">

**Drive in BeamNG.drive and watch a real BMW F10 cluster respond on your desk.**

[简体中文](README.md) · English · [Installation](docs/START.en.md) · [Bench guide](docs/WORKSHOP.en.md) · [Build guide](docs/DEVELOPMENT.md)

<a href="https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip"><img width="288" src="docs/assets/en.svg" alt="Download player pack"></a>

**[Player pack](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip)**　·　[CCE4](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip)　·　[CCE3](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip)　·　[SHA-256](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/SHA256SUMS.txt)　·　[Releases](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases)

</div>

> [!IMPORTANT]
> **Bench only.** Designed for the Johnson Controls **9291408-01** standard F10 cluster, a 4 MB ESP32 and an 8 MHz MCP2515. Do not connect to a road vehicle.

## Which download do I need?

| Goal | Download | Next step |
| --- | --- | --- |
| Try the dashboard | [Online demo](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/) | Simulated telemetry and manual overrides. Hardware controls require an ESP32 |
| Set up a Windows bench | Player pack | Read the [installation guide](docs/START.en.md) before flashing. Firmware and both mods are included |
| Update a mod | **One** of CCE4 or CCE3 | Keep the mod zipped. Remove the previous version before installing |
| Modify the firmware | [Source](firmware-extension) | Use the [pinned build instructions](docs/DEVELOPMENT.md) |

## Let the cluster drive itself for 14 seconds

Before installing the game mod, connect to the [dashboard](http://carcluster.local/bench) on your bench network. Open 演示 and click 模拟驾驶.

![Actual demo controls with sweep and local audio options](docs/assets/demo-panel.png)

Watch the tach rise to idle. The left indicator flashes, speed builds to 70 km/h and the tach drops twice as the simulated car changes gear. At eight seconds it starts slowing down with the right indicator on. It comes to a stop, shifts into Park and shuts down. The ESP32 runs this sequence without the game.

If only the browser moves, check the CAN counters in 诊断与测试 → 仪表通信 before changing game settings.

## Hold half a tank while you drive

On the right of the dashboard, change 油量 % to 50. Leave the other five channels alone. The counter should read 手动 1 / 6. Accelerate and shift in the game. The fuel needle stays at half while speed and RPM keep moving.

Click the manual label next to fuel to release just that channel. The top button 全部跟随游戏 returns all six to game control.

| Sport+ with all channels following the game | Eco Pro with a manual drive mode |
| :---: | :---: |
| ![Sport+](docs/assets/sport-plus.png) | ![Eco Pro](docs/assets/eco-pro.png) |

The Eco Pro screenshot shows the same idea applied to drive mode. Select 游戏联动 in the mode strip to release the mode without losing a separate fuel override.

## Replay a shift or play a song

- **Replay.** After a second-to-third upshift, click 回放 10 秒. The board keeps up to 100 samples about 100 ms apart. Watch RPM dip as speed rises. The game itself keeps running.
- **Stereo needles.** End game input, expand 音乐跳针与圣诞树灯光秀 and choose a local track. Start at sensitivity 3. Bass from the left channel drives speed and the right drives RPM. Choose 双针镜像 for synchronized needles. Audio stays on your computer.
- **Light show.** Try 经典圣诞树 for 14 seconds of lamp patterns, or select 专属编舞 for a 36-second bell arrangement synthesized in the browser.

## Turn a lamp into a shift cue

![A 6000 rpm threshold and 800 ms blink cycle](docs/assets/rpm-rule.png)

The custom lamp rules support up to 12 speed or RPM triggers. The example flashes at 6000 rpm and releases at 5950 to avoid chatter. For a car with a valid 7000 rpm redline, the automatic shift cue can instead follow 95% of redline, or 6650 rpm. [Set up both options in the bench guide](docs/WORKSHOP.en.md).

## What actually lit up?

On 7 December 2026 we recorded 42 manual checks on one 9291408-01. Eleven lit just a lamp, ten lit a lamp and the LCD, and thirteen appeared only on the LCD. Six did not respond and two were unrecorded. The seatbelt lamp stayed dark, but CC 91 appeared on the LCD. [Full results in Chinese](docs/FEATURES.md).

The [Lua mod](beamng-mod/lua/vehicle/protocols/carcluster_9291408.lua) adds vehicle signals to the same UDP destination as OutGauge. The [ESP32 extension](firmware-extension/BenchFeatures.cpp) drives the bench even with the browser closed. Explore the [three-point needle check, fuel setup and diagnostics](docs/WORKSHOP.en.md) or [build from source](docs/DEVELOPMENT.md).

All control panel screenshots use test inputs. Historical observations refer to the physical cluster.


**Network and version** · The upstream web server includes a shared example key. Use a trusted LAN, keep the device off the public internet and do not rely on the bundled certificate for identity. This package uses the 2026-12-18 Daily build. No fresh compilation, in-game test or hardware test was performed for this publication.

Based on [r00li/CarCluster](https://github.com/r00li/CarCluster). See [license](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
