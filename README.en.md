# BMW F10 × BeamNG.drive

[简体中文](README.md) · English · [Windows setup](docs/START.en.md) · [Wiring](docs/WIRING.en.md)

Drive a BMW F10 instrument cluster from BeamNG.drive. An ESP32 on your desk receives telemetry over Wi-Fi and sends it to the cluster over CAN. Shift up in the game and watch the tach needle drop while the speedometer keeps climbing.

<a href="https://fry88888.github.io/BeamNG-BMW-F10-Cluster/"><img src="docs/assets/demo-en.svg" width="225" alt="Try the dashboard online"></a> <a href="https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip"><img src="docs/assets/en.svg" width="225" alt="Download the Windows player pack"></a>

[![Panorama dashboard in Comfort mode](docs/assets/comfort.png)](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/)

*Dashboard screenshot with simulated inputs.* [Try it in your browser](https://fry88888.github.io/BeamNG-BMW-F10-Cluster/). Select **Sport+**, then drag the speed slider. Speed stays where you set it while RPM keeps changing. Click **手动** beside speed to release it. No hardware required.

## Check the part number first

The reference bench pairs a **Johnson Controls 9291408-01** cluster (260 km/h, 8,000 rpm) with a **4 MB ESP32** and an **8 MHz MCP2515**. Check the rear label and the crystal on your CAN board. Other F10 variants may differ in pinout, lamps or LCD messages. [Wiring and power requirements](docs/WIRING.en.md)

> Use a standalone bench only. Never connect it to a road vehicle. The firmware includes a shared example key. Keep the dashboard on a trusted LAN.

## What to download

- **First installation** — Get the [Windows player pack](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/BMW-F10-Daily-20261218.zip). Extract it and follow the [setup guide](docs/START.en.md). Flashing replaces the partition table and firmware. Both mods are included. The installer selects CCE4.
- **Mod update** — With compatible firmware already installed, exit the game and remove the old mod. Copy **one** archive into your active user folder’s `mods` directory without extracting it. Choose [CCE4](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip) for redline and detailed fault signals or [CCE3](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip) for the basic extension.

[Daily 2026-12-18 release and checksums](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/tag/daily-2026-12-18) · [Build from source](docs/DEVELOPMENT.md)

## Give the needles a workout

Before opening the game, visit `/bench` on the ESP32. Choose **仪表演示 → 模拟驾驶** for a 14-second run through startup, shifts, braking and shutdown. Once the needles respond, set up OutGauge. You can close the browser while driving.

- [Replay a shift or drive the needles with a song](docs/SHOW.en.md)
- [Calibrate the fuel gauge and set a shift light](docs/WORKSHOP.en.md)
- [See which warnings appeared on the test cluster](docs/FEATURES.en.md)

Built on [r00li/CarCluster](https://github.com/r00li/CarCluster). Thanks to r00li for the cluster drivers. [GPLv3](LICENSE) · [Third-party licenses and credits](THIRD_PARTY_NOTICES.md)
