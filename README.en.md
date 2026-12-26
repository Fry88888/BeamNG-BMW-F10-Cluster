# BMW F10 × BeamNG.drive

![Panorama · Comfort](docs/assets/comfort.png)

<p align="center"><sub>Panorama · Comfort | Control panel screenshot from a browser test. Readings and connection status are simulated.</sub></p>

<div align="center">

**Drive in BeamNG.drive and watch a real BMW F10 cluster respond on your desk.**

[简体中文](README.md) · English · [Installation](docs/START.en.md) · [Build guide](docs/DEVELOPMENT.md)

<a href="https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip"><img width="288" src="docs/assets/en.svg" alt="Download player pack"></a>

**[Player pack](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip)**　·　[CCE4](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip)　·　[CCE3](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip)　·　[SHA-256](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/SHA256SUMS.txt)　·　[Releases](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases)

</div>

> [!IMPORTANT]
> **Bench only.** Designed for the Johnson Controls **9291408-01** standard F10 cluster, a 4 MB ESP32 and an 8 MHz MCP2515. Do not connect to a road vehicle.

## 🏁 Choose your starting point

| Goal | Download | Next step |
| --- | --- | --- |
| Preview without hardware | Player pack | Extract it and open `Panorama-preview.html` for simulated data |
| Set up a Windows bench | Player pack | Read the [installation guide](docs/START.en.md) before flashing. Firmware and both mods are included |
| Update a mod | **One** of CCE4 or CCE3 | Keep the mod zipped. Remove the previous version before installing |
| Modify the firmware | [Source](firmware-extension) | Use the [pinned build instructions](docs/DEVELOPMENT.md) |

## Panorama · Dashboard views

| Sport+ · Game control | Eco Pro · Mixed control |
| :---: | :---: |
| [![Sport+](docs/assets/sport-plus.png)](docs/assets/sport-plus.png) | [![Eco Pro](docs/assets/eco-pro.png)](docs/assets/eco-pro.png) |
| The browser test switches to Sport+ with the game controlling all six channels. | The offline preview overrides driving mode while the other five channels follow simulated game input. |

Select either screenshot for the full view. Both use test data.

## 🎛 What moves on the bench?

| Instrument | Try this | What to expect |
| --- | --- | --- |
| Speed and RPM | Hold 60 km/h in manual mode | Compare the pointer with the scale. Smoothing is independent for each gauge |
| Fuel and temperature | Set fuel to half, then return to game control | The small temperature gauge reads oil, not coolant. The LCD can show coolant separately |
| Transmission | Switch between automatic and manual | P, R, N, D, S and M are supported. Some higher gears are displayed as 8 |
| Lighting | Toggle high beams and indicators | Muting the physical indicators also hides the arrows |
| Driving modes | Select Comfort or Sport | The Panorama theme changes with the mode. Automatic changes need vehicle data |
| Body and faults | Open the driver's door | Check the input in diagnostics first. A received signal does not guarantee a dedicated lamp |

## 🎵 Try it without the game

Open the [local demo tab](http://carcluster.local/bench#demo) on a configured bench. Run a 14-second simulated drive, compare three needle sweeps, or use a local audio file to drive speed and RPM from separate channels. Stop the demo and restore game control before driving again.

## 📡 From game to gauges

OutGauge supplies basic telemetry. CCE adds vehicle-specific signals on the same UDP destination. The ESP32 also hosts a local dashboard, so you can test the hardware before installing the mod.

```text
BeamNG.drive  →  UDP 1102  →  ESP32  →  MCP2515  →  CAN  →  F10
                              ↑
                       Browser /bench
```

## 🔬 Bench record

The 7 December 2026 log covers **42 checks** on one 9291408-01 cluster. **34 produced a visible response** (11 lamp only, 10 lamp and LCD, 13 LCD only), six produced no response and two were unrecorded. These are manual observations, not a count of automatic features supported by every vehicle. [Detailed results in Chinese](docs/FEATURES.md)

## 📚 Guides

[Install and troubleshoot](docs/START.en.md) · [Build from source](docs/DEVELOPMENT.md) · [Packet layout (中文)](docs/CCE-protocol.md) · [Demo modes (中文)](docs/9291408-show.md)

**Network and version** · The upstream web server includes a shared example key. Use a trusted LAN, keep the device off the public internet and do not rely on the bundled certificate for identity. This package uses the 2026-12-18 Daily build. No fresh compilation, in-game test or hardware test was performed for this publication.

Based on [r00li/CarCluster](https://github.com/r00li/CarCluster). See [license](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
