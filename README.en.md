# BeamNG-BMW-F10-Cluster

[简体中文](README.md) · English · [Build guide](docs/DEVELOPMENT.md)

Drive the speedometer, tachometer, gear indicator and lamps on a BMW F10 cluster from BeamNG.drive. The browser dashboard also lets you move the needles manually and check incoming telemetry.

**Bench setup** · Johnson Controls 9291408-01, 4 MB ESP32 and 8 MHz MCP2515. Other clusters may have different lamps, displays or buttons. Keep this setup separate from any road vehicle.

## Download the BeamNG mod

[CCE4 (default)](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408-cce4.zip) · [CCE3](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases/download/daily-2026-12-18/carcluster_9291408.zip) · [Releases](https://github.com/Fry88888/BeamNG-BMW-F10-Cluster/releases)

Already running compatible firmware? Exit the game, copy one unopened ZIP into the active user folder's mods directory and follow step 5 below. Neither mod contains firmware. See the [build guide](docs/DEVELOPMENT.md) if you do not have the player pack.

## Windows installation for existing player packs

1. Locate your copy of BMW-F10-Daily-20261218.zip and extract the entire package into a writable folder. Open `Panorama-preview.html` for a simulated preview. Review the [wiring notes in Chinese](hardware-wiring.md) and verify your board before connecting power.
2. **Flashing replaces the partition table and firmware.** Use a dedicated board. With power disconnected, temporarily disconnect D2 from INT as described in the package. Connect USB only, close serial monitors and run `1-Flash.cmd`. Check the COM port before typing `FLASH`. Keep the backup. Stop on an unknown partition or error. After success disconnect power, restore the connection and verify the wiring before powering the bench.
3. For first setup, connect to the CarCluster access point using the default credentials in section three of `README.txt`. Open `http://192.168.4.1/` to select a 2.4 GHz network. Join the same trusted LAN and open the [dashboard](http://carcluster.local/bench). If name resolution fails, use the device IP followed by `/bench`. Try manual mode (全部手动), then restore game control (全部跟随游戏).
4. Exit BeamNG.drive. Open the active user folder from the launcher. Run `2-Install-Mod.cmd` and select its `mods` directory, or copy the inner ZIP from the package's `mods` folder there without unpacking it.
5. Enable the mod. Under **Options → Other → Protocols**, enable OutGauge UDP and other protocols. Enter the cluster IP without a URL prefix and use port **1102**. Load a vehicle and check the tachometer.

## Choose one protocol

CCE4 in `mods/` is the package default and adds more fault, redline and reload information. For the basic extension, remove CCE4 and use CCE3 from `optional/`. Never enable both.

If only manual mode works, check game control, the destination IP, UDP port and network isolation. For missing lights or door signals, try another vehicle. Available signals vary by model.

**Network and version** · The upstream web server includes a shared example key. Use a trusted LAN, keep the device off the public internet and do not rely on the bundled certificate for identity. This package uses the 2026-12-18 Daily build. No fresh compilation, in-game test or hardware test was performed for this publication.

Based on [r00li/CarCluster](https://github.com/r00li/CarCluster). See [license](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
